#include "orderbook/order_book.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <random>
#include <set>

using namespace ob;
#define CHECK(x) do { if (!(x)) { std::cerr << "FAIL line " << __LINE__ << ": " #x "\n"; std::exit(1); } } while (0)

static bool same(const Events& a, const Events& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const Event& x, const Event& y) {
        return x.kind == y.kind && x.id == y.id && x.taker == y.taker && x.price == y.price
            && x.qty == y.qty && x.reason == y.reason;
    });
}

// Slow but obviously simple version: one list, kept in arrival order.
struct Reference {
    struct O { Num id; Side side; Num price, qty; };
    std::vector<O> book;
    std::set<Num> used;

    int find(Num id) const {
        for (std::size_t i = 0; i < book.size(); ++i) if (book[i].id == id) return int(i);
        return -1;
    }
    static bool fits(Side s, Type t, Num limit, Num p) {
        return t == Type::Market || (s == Side::Buy ? p <= limit : p >= limit);
    }
    void execute(Num id, Side s, Type t, Num price, Num qty, Events& out) {
        Num available = 0;
        for (auto& o : book) if (o.side != s && fits(s, t, price, o.price)) available += o.qty;
        while (qty > 0 && !(t == Type::FOK && available < qty)) {
            int best = -1;
            for (int i = 0; i < int(book.size()); ++i) {
                const O& o = book[i];
                if (o.side == s || !fits(s, t, price, o.price)) continue;
                if (best < 0 || (s == Side::Buy ? o.price < book[best].price : o.price > book[best].price)) best = i;
            }
            if (best < 0) break;
            Num n = std::min(qty, book[best].qty);
            out.push_back({Kind::Trade, book[best].id, id, book[best].price, n});
            qty -= n;
            book[best].qty -= n;
            if (book[best].qty == 0) book.erase(book.begin() + best);
        }
        if (qty == 0) return;
        if (t == Type::Limit) book.push_back({id, s, price, qty});
        else out.push_back({Kind::Cancel, id, 0, 0, qty});
    }
    static void reject(Num id, Reason r, Events& out) { out.push_back({Kind::Reject, id, 0, 0, 0, r}); }
    void add(Num id, Side s, Type t, Num price, Num qty, Events& out) {
        if (used.count(id)) return reject(id, Reason::Duplicate, out);
        if (qty <= 0 || (t != Type::Market && price <= 0)) return reject(id, Reason::Invalid, out);
        used.insert(id);
        out.push_back({Kind::Accept, id});
        execute(id, s, t, price, qty, out);
    }
    void cancel(Num id, Events& out) {
        int i = find(id);
        if (i < 0) return reject(id, Reason::Unknown, out);
        out.push_back({Kind::Accept, id});
        out.push_back({Kind::Cancel, id, 0, 0, book[i].qty});
        book.erase(book.begin() + i);
    }
    void modify(Num id, Num price, Num qty, Events& out) {
        int i = find(id);
        if (i < 0) return reject(id, Reason::Unknown, out);
        if (price <= 0 || qty <= 0) return reject(id, Reason::Invalid, out);
        out.push_back({Kind::Accept, id});
        if (price == book[i].price && qty <= book[i].qty) { book[i].qty = qty; return; }
        Side s = book[i].side;
        book.erase(book.begin() + i);
        execute(id, s, Type::Limit, price, qty, out);
    }
};

static void unit() {
    OrderBook b;
    Events e;
    b.add(1, Side::Sell, Type::Limit, 101, 5, e);
    b.add(2, Side::Sell, Type::Limit, 101, 5, e);
    e.clear();
    b.add(3, Side::Buy, Type::Limit, 102, 7, e);
    CHECK(same(e, {{Kind::Accept, 3}, {Kind::Trade, 1, 3, 101, 5}, {Kind::Trade, 2, 3, 101, 2}}));

    e.clear(); b.add(4, Side::Buy, Type::FOK, 101, 4, e);   // only 3 available
    CHECK(same(e, {{Kind::Accept, 4}, {Kind::Cancel, 4, 0, 0, 4}}));
    e.clear(); b.add(5, Side::Buy, Type::IOC, 101, 4, e);
    CHECK(same(e, {{Kind::Accept, 5}, {Kind::Trade, 2, 5, 101, 3}, {Kind::Cancel, 5, 0, 0, 1}}));
    e.clear(); b.add(6, Side::Sell, Type::Market, 0, 2, e);
    CHECK(same(e, {{Kind::Accept, 6}, {Kind::Cancel, 6, 0, 0, 2}}));

    e.clear(); b.add(1, Side::Buy, Type::Limit, 9, 1, e);
    CHECK(e[0].reason == Reason::Duplicate);
    e.clear(); b.add(7, Side::Buy, Type::Limit, 0, 1, e);
    CHECK(e[0].reason == Reason::Invalid);
    e.clear(); b.cancel(99, e);
    CHECK(e[0].reason == Reason::Unknown);

    // Reducing keeps priority; increasing loses it.
    b.add(10, Side::Buy, Type::Limit, 50, 5, e);
    b.add(11, Side::Buy, Type::Limit, 50, 5, e);
    b.modify(10, 50, 3, e);
    e.clear(); b.add(12, Side::Sell, Type::IOC, 50, 1, e);
    CHECK(e[1].id == 10);
    b.modify(10, 50, 9, e);
    e.clear(); b.add(13, Side::Sell, Type::IOC, 50, 1, e);
    CHECK(e[1].id == 11);
    e.clear(); b.cancel(11, e);
    CHECK(same(e, {{Kind::Accept, 11}, {Kind::Cancel, 11, 0, 0, 4}}));
}

static void differential() {
    OrderBook b;
    Reference r;
    std::mt19937 rng(42);
    auto pick = [&](int n) { return Num(rng() % n); };
    Num next = 1, added = 0, traded = 0, cancelled = 0;

    for (int i = 0; i < 100000; ++i) {
        Events x, y;
        Num op = pick(10), price = pick(21), qty = pick(20);  // includes invalid zeros
        Num id = 1 + pick(int(next));
        if (op < 6) {
            if (pick(20)) id = next++;                        // sometimes a duplicate
            Side s = pick(2) ? Side::Buy : Side::Sell;
            Type t = static_cast<Type>(pick(4));
            b.add(id, s, t, price, qty, x);
            r.add(id, s, t, price, qty, y);
            if (x[0].kind == Kind::Accept) added += qty;
        } else if (op < 8) {
            b.cancel(id, x);
            r.cancel(id, y);
        } else {
            Num before = b.remaining(id);
            b.modify(id, price, qty, x);
            r.modify(id, price, qty, y);
            if (x[0].kind == Kind::Accept) added += qty - before;
        }
        CHECK(same(x, y));
        CHECK(!b.crossed());
        for (const Event& e : x) {
            if (e.kind == Kind::Trade) traded += 2 * e.qty;   // uses up both sides
            if (e.kind == Kind::Cancel) cancelled += e.qty;
        }
        CHECK(added == traded + cancelled + b.resting_total());
    }
}

int main() {
    unit();
    differential();
    std::cout << "All tests passed\n";
}
