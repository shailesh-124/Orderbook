# Design note

## Data structures
- Bids and asks: `std::map<price, std::list<Order>>`; the list is the queue, oldest first.
- `std::unordered_map<id, {side, price, iterator}>` finds resting orders.
- `std::unordered_set<id>` remembers used IDs.
- All of these take memory from one `std::pmr::unsynchronized_pool_resource`.
- The engine returns events; only `main.cpp` reads and prints text.

## Complexity per operation
P = price levels, K = orders filled, D = depth requested, M = orders at the levels visited.

| Operation | Cost (hash operations are average case) |
|---|---|
| Add (resting) | O(log P) |
| Match | O(K log P) worst case |
| FOK check | O(P + M) |
| Cancel | O(log P) |
| Modify in place | O(1) |
| Modify, loses priority | O(log P) plus matching |
| Print depth | O(D + M) |

## Choices where the task is silent
A repeated ID is DUPLICATE even if other fields are invalid. The price of a market order is ignored.
A rejected new order does not use up its ID. A malformed line gives REJECT,id,INVALID.
