#pragma once

namespace ob {

// Design your own interface. Keep parsing and printing out of the engine.
class OrderBook {};
    #pragma once
#include <list>
#include <map>
#include <memory_resource>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ob {

using Num = long long;
enum class Side { Buy, Sell };
enum class Type { Limit, Market, IOC, FOK };
enum class Kind { Accept, Trade, Cancel, Reject, Bid, Ask };
enum class Reason { None, Duplicate, Unknown, Invalid };

// Something that happened. The engine returns these; main.cpp prints them.
struct Event {
    Kind kind;
    Num id = 0;      // order ID (the maker's ID for a trade)
    Num taker = 0;   // only for trades
    Num price = 0;
    Num qty = 0;
    Reason reason = Reason::None;
};
using Events = std::vector<Event>;

class OrderBook {
public:
    void add(Num id, Side side, Type type, Num price, Num qty, Events& out);
    void cancel(Num id, Events& out);
    void modify(Num id, Num price, Num qty, Events& out);
    void depth(Num levels, Events& out) const;

    // Helpers for tests
    bool crossed() const;
    Num remaining(Num id) const;
    Num resting_total() const;

private:
    struct Order { Num id; Num qty; };
    using Queue = std::pmr::list<Order>;     // front = arrived first
    using Levels = std::pmr::map<Num, Queue>;// price -> queue, sorted by price
    struct Location { Side side; Num price; Queue::iterator it; };

    // Memory pool: reuses freed blocks instead of asking the system each time.
    // It must be declared first, so that it is destroyed last.
    std::pmr::unsynchronized_pool_resource pool_;
    Levels bids_{&pool_}, asks_{&pool_};
    std::pmr::unordered_map<Num, Location> index_{&pool_}; // resting orders by ID
    std::pmr::unordered_set<Num> used_{&pool_};            // every ID ever accepted

    bool can_fill(Side side, Type type, Num price, Num qty) const;
    void execute(Num id, Side side, Type type, Num price, Num qty, Events& out);
    void remove(Num id);
};

}  // namespace ob

}  // namespace ob
