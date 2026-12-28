#include "../include/orderbook/order_book.hpp"
#include <charconv>
#include <fstream>
#include <iostream>
#include <string>
#include <string_view>

using namespace ob;

static bool number(std::string_view s, Num& value) {
    auto result = std::from_chars(s.data(), s.data() + s.size(), value);
    return result.ec == std::errc() && result.ptr == s.data() + s.size();
}

// Splits a line at commas without allocating memory.
struct Parts {
    std::string_view field[6];
    std::size_t count = 0;
    std::string_view operator[](std::size_t i) const { return field[i]; }
    std::size_t size() const { return count; }
};
static Parts split(std::string_view line) {
    Parts p;
    while (true) {
        auto comma = line.find(',');
        if (p.count < 6) p.field[p.count] = line.substr(0, comma);
        ++p.count;   // more than 6 fields makes the line invalid
        if (comma == std::string_view::npos) return p;
        line.remove_prefix(comma + 1);
    }
}

static void run(std::string_view line, OrderBook& book, Events& out) {
    auto p = split(line);
    Num id = 0, price = 0, qty = 0;
    if (p.size() > 1) number(p[1], id);

    if (p[0] == "N" && p.size() == 6 && number(p[1], id) && number(p[4], price) && number(p[5], qty)
        && (p[2] == "B" || p[2] == "S")) {
        Side side = p[2] == "B" ? Side::Buy : Side::Sell;
        if (p[3] == "LIMIT") return book.add(id, side, Type::Limit, price, qty, out);
        if (p[3] == "MARKET") return book.add(id, side, Type::Market, price, qty, out);
        if (p[3] == "IOC") return book.add(id, side, Type::IOC, price, qty, out);
        if (p[3] == "FOK") return book.add(id, side, Type::FOK, price, qty, out);
    }
    if (p[0] == "C" && p.size() == 2 && number(p[1], id)) return book.cancel(id, out);
    if (p[0] == "M" && p.size() == 4 && number(p[1], id) && number(p[2], price) && number(p[3], qty))
        return book.modify(id, price, qty, out);
    if (p[0] == "P" && p.size() == 2 && number(p[1], qty)) return book.depth(qty, out);

    out.push_back({Kind::Reject, id, 0, 0, 0, Reason::Invalid});
}

// Adds one event to the output text. to_chars is much faster than <<.
static void print(const Event& e, std::string& text) {
    static const char* reasons[] = {"", "DUPLICATE", "UNKNOWN", "INVALID"};
    static const char* names[] = {"ACCEPT", "TRADE", "CANCEL", "REJECT", "BID", "ASK"};
    auto add = [&](Num n) {
        char digits[24];
        auto end = std::to_chars(digits, digits + sizeof digits, n).ptr;
        text += ',';
        text.append(digits, end);
    };
    text += names[static_cast<int>(e.kind)];
    switch (e.kind) {
        case Kind::Accept: add(e.id); break;
        case Kind::Trade:  add(e.id); add(e.taker); add(e.price); add(e.qty); break;
        case Kind::Cancel: add(e.id); add(e.qty); break;
        case Kind::Reject: add(e.id); text += ','; text += reasons[static_cast<int>(e.reason)]; break;
        case Kind::Bid:
        case Kind::Ask:    add(e.price); add(e.qty); break;
    }
    text += '\n';
}

int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "usage: orderbook <command_file>\n"; return 2; }
    std::ifstream file(argv[1]);
    if (!file) { std::cerr << "cannot open file\n"; return 1; }
    std::ios::sync_with_stdio(false);

    OrderBook book;
    Events out;
    std::string line, text;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();  // Windows files
        if (line.empty()) continue;
        out.clear();
        run(line, book, out);
        for (const Event& e : out) print(e, text);
        if (text.size() > 65536) { std::cout << text; text.clear(); }  // write in big chunks
    }
    std::cout << text;
}
