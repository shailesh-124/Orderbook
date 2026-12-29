#include "orderbook/order_book.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <random>

using namespace ob;
using Clock = std::chrono::steady_clock;

struct Command { int op; Num id; Side side; Type type; Num price, qty; };

static void report(const char* name, std::vector<long long>& v) {
    if (v.empty()) return;
    std::sort(v.begin(), v.end());
    auto at = [&](double p) { return v[std::size_t(p * double(v.size() - 1))]; };
    std::cout << name << " ns: p50=" << at(.50) << " p99=" << at(.99) << " p99.9=" << at(.999)
              << " samples=" << v.size() << '\n';
}

int main() {
    // Mix: 55% limit, 5% market, 5% IOC, 5% FOK, 20% cancel, 10% modify
    std::mt19937_64 rng(12345);
    std::vector<Command> commands;
    Num next = 1;
    for (int i = 0; i < 1000000; ++i) {
        int roll = int(rng() % 100);
        Command c{0, 0, rng() % 2 ? Side::Buy : Side::Sell, Type::Limit, 0, Num(1 + rng() % 100)};
        c.price = (c.side == Side::Buy ? 990 : 1010) + Num(rng() % 41) - 20;
        if (roll < 70) {
            c.id = next++;
            if (roll >= 55) c.type = roll < 60 ? Type::Market : roll < 65 ? Type::IOC : Type::FOK;
        } else {
            c.op = roll < 90 ? 1 : 2;
            c.id = std::max<Num>(1, next - 1 - Num(rng() % 1000));  // a recent order
        }
        commands.push_back(c);
    }
    auto run = [](OrderBook& b, const Command& c, Events& out) {
        out.clear();
        if (c.op == 0) b.add(c.id, c.side, c.type, c.price, c.qty, out);
        else if (c.op == 1) b.cancel(c.id, out);
        else b.modify(c.id, c.price, c.qty, out);
    };
    Events out;
    out.reserve(1024);

    // Pass 1: throughput (no per-command timer)
    OrderBook first;
    auto start = Clock::now();
    for (const auto& c : commands) run(first, c, out);
    std::chrono::duration<double> seconds = Clock::now() - start;
    std::cout << "commands/sec: " << Num(double(commands.size()) / seconds.count()) << '\n';

    // Pass 2: latency. "match" = any command that traded. Rejections are skipped.
    OrderBook second;
    std::vector<long long> add, cancel, match;
    for (const auto& c : commands) {
        auto t0 = Clock::now();
        run(second, c, out);
        auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now() - t0).count();
        if (out.empty() || out[0].kind == Kind::Reject) continue;
        bool traded = std::any_of(out.begin(), out.end(), [](const Event& e) { return e.kind == Kind::Trade; });
        if (traded) match.push_back(ns);
        else if (c.op == 0) add.push_back(ns);
        else if (c.op == 1) cancel.push_back(ns);
    }
    report("add", add);
    report("cancel", cancel);
    report("match", match);
}

