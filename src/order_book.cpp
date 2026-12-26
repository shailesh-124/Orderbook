#include "orderbook/order_book.hpp"
#include "../include/orderbook/order_book.hpp"
#include <iterator>

namespace ob {
namespace {
// Is the resting price good enough for the incoming order?
bool acceptable(Side side, Type type, Num limit, Num resting) {
    if (type == Type::Market) return true;
    return side == Side::Buy ? resting <= limit : resting >= limit;
}
}  // namespace

void OrderBook::add(Num id, Side side, Type type, Num price, Num qty, Events& out) {
    if (used_.count(id)) {
        out.push_back({Kind::Reject, id, 0, 0, 0, Reason::Duplicate});
        return;
    }
    if (qty <= 0 || (type != Type::Market && price <= 0)) {
        out.push_back({Kind::Reject, id, 0, 0, 0, Reason::Invalid});
        return;
    }
    used_.insert(id);
    out.push_back({Kind::Accept, id});
    execute(id, side, type, price, qty, out);
}

bool OrderBook::can_fill(Side side, Type type, Num price, Num qty) const {
    const Levels& other = side == Side::Buy ? asks_ : bids_;
    // Returns true once enough quantity has been found.
    auto take = [&](const Levels::value_type& level) {
        if (!acceptable(side, type, price, level.first)) return false;
        for (const Order& o : level.second) {
            if (o.qty >= qty) return true;
            qty -= o.qty;
        }
        return false;
    };
    if (side == Side::Buy) {   // cheapest sellers first
        for (auto it = other.begin(); it != other.end(); ++it) {
            if (!acceptable(side, type, price, it->first)) break;
            if (take(*it)) return true;
        }
    } else {                   // highest buyers first
        for (auto it = other.rbegin(); it != other.rend(); ++it) {
            if (!acceptable(side, type, price, it->first)) break;
            if (take(*it)) return true;
        }
    }
    return false;
}

void OrderBook::execute(Num id, Side side, Type type, Num price, Num qty, Events& out) {
    if (type == Type::FOK && !can_fill(side, type, price, qty)) {
        out.push_back({Kind::Cancel, id, 0, 0, qty});
        return;
    }
    Levels& other = side == Side::Buy ? asks_ : bids_;
    while (qty > 0 && !other.empty()) {
        auto level = side == Side::Buy ? other.begin() : std::prev(other.end());
        if (!acceptable(side, type, price, level->first)) break;

        Order& maker = level->second.front();
        Num traded = qty < maker.qty ? qty : maker.qty;
        out.push_back({Kind::Trade, maker.id, id, level->first, traded});
        qty -= traded;
        maker.qty -= traded;

        if (maker.qty == 0) {
            index_.erase(maker.id);
            level->second.pop_front();
            if (level->second.empty()) other.erase(level);
        }
    }
    if (qty == 0) return;

    if (type == Type::Limit) {   // wait in the book
        Levels& own = side == Side::Buy ? bids_ : asks_;
        Queue& queue = own[price];
        queue.push_back({id, qty});
        index_[id] = {side, price, std::prev(queue.end())};
    } else {
        out.push_back({Kind::Cancel, id, 0, 0, qty});
    }
}

void OrderBook::remove(Num id) {
    Location loc = index_.at(id);
    Levels& levels = loc.side == Side::Buy ? bids_ : asks_;
    auto level = levels.find(loc.price);
    level->second.erase(loc.it);
    if (level->second.empty()) levels.erase(level);
    index_.erase(id);
}

void OrderBook::cancel(Num id, Events& out) {
    auto found = index_.find(id);
    if (found == index_.end()) {
        out.push_back({Kind::Reject, id, 0, 0, 0, Reason::Unknown});
        return;
    }
    out.push_back({Kind::Accept, id});
    out.push_back({Kind::Cancel, id, 0, 0, found->second.it->qty});
    remove(id);
}

void OrderBook::modify(Num id, Num price, Num qty, Events& out) {
    auto found = index_.find(id);
    if (found == index_.end()) {
        out.push_back({Kind::Reject, id, 0, 0, 0, Reason::Unknown});
        return;
    }
    if (price <= 0 || qty <= 0) {
        out.push_back({Kind::Reject, id, 0, 0, 0, Reason::Invalid});
        return;
    }
    out.push_back({Kind::Accept, id});
    Location loc = found->second;
    if (price == loc.price && qty <= loc.it->qty) {  // keeps its place in line
        loc.it->qty = qty;
        return;
    }
    remove(id);                                      // loses its place
    execute(id, loc.side, Type::Limit, price, qty, out);
}

void OrderBook::depth(Num levels, Events& out) const {
    auto emit = [&](Kind kind, const Levels::value_type& level) {
        Num total = 0;
        for (const Order& o : level.second) total += o.qty;
        out.push_back({kind, 0, 0, level.first, total});
    };
    Num n = 0;
    for (auto it = bids_.rbegin(); it != bids_.rend() && n < levels; ++it, ++n) emit(Kind::Bid, *it);
    n = 0;
    for (auto it = asks_.begin(); it != asks_.end() && n < levels; ++it, ++n) emit(Kind::Ask, *it);
}

bool OrderBook::crossed() const {
    return !bids_.empty() && !asks_.empty() && bids_.rbegin()->first >= asks_.begin()->first;
}
Num OrderBook::remaining(Num id) const {
    auto found = index_.find(id);
    return found == index_.end() ? 0 : found->second.it->qty;
}
Num OrderBook::resting_total() const {
    Num total = 0;
    for (const auto& entry : index_) total += entry.second.it->qty;
    return total;
}

}  // namespace ob
