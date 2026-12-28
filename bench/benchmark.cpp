#include "orderbook/order_book.hpp"
#include <iostream>
#include <random>

using namespace ob;

struct Command { int op; Num id; Side side; Type type; Num price, qty; };

int main() {
    std::mt19937_64 rng(12345);
    std::vector<Command> commands;
    Num next = 1;
    for (int i = 0; i < 1000000; ++i) {
        Command c{0, 0, rng() % 2 ? Side::Buy : Side::Sell, Type::Limit, 0, Num(1 + rng() % 100)};
        c.price = (c.side == Side::Buy ? 990 : 1010) + Num(rng() % 41) - 20;
        c.id = next++;
        commands.push_back(c);
    }
    std::cout << "commands: " << commands.size() << '\n';
}

