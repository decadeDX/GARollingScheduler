#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

#include "model/Order.h"

namespace npsa {

// 管理可见订单。动态调度只追加已经到达的合同，订单池下标与执行记录一一对应。
class OrderManager {
public:
    // 滚动仿真从空池开始，后续按到达顺序调用 addOrder。
    OrderManager() = default;

    // 静态实验直接用订单编号访问数组，因此装入整批订单时要求编号从 0 连续递增。
    explicit OrderManager(std::vector<Order> orders) : orders_(std::move(orders)) {
        for (std::size_t index = 0; index < orders_.size(); ++index) {
            if (orders_[index].id != static_cast<int>(index)) {
                throw std::invalid_argument("Order IDs must be contiguous vector indices");
            }
        }
    }

    // 返回按入池顺序保存的只读订单集合，已完成订单仍保留供最终结算。
    [[nodiscard]] const std::vector<Order>& orders() const noexcept {
        return orders_;
    }

    // 按原始合同编号查找，允许编号不连续，找不到时抛出 out_of_range。
    [[nodiscard]] const Order& orderById(const int orderId) const {
        const auto it = std::ranges::find(orders_, orderId, &Order::id);
        if (it == orders_.end()) {
            throw std::out_of_range("Unknown order ID");
        }
        return *it;
    }

    // 动态订单按到达顺序入池，合同编号无需连续，交期不随重排改变。
    void addOrder(Order order, const double hoursPerDay) {
        if (order.id < 0 || std::ranges::find(orders_, order.id, &Order::id) != orders_.end()) {
            throw std::invalid_argument("Invalid or duplicate order ID");
        }
        // 向上取到下一次排产时刻。恰在 08:00 到达可当场排产，首日前到达的订单统一从 0 开始。
        order.releaseTime = std::max(0.0, std::ceil(order.arrivalTime / hoursPerDay)) * hoursPerDay;
        orders_.push_back(order);
    }

private:
    std::vector<Order> orders_;  // 保存合同原始编号和交期，局部重编号只改求解副本。
};

}  // namespace npsa
