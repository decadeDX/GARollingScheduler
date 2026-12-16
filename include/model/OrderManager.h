#pragma once

#include <cstddef>
#include <stdexcept>
#include <utility>
#include <vector>

#include "model/Order.h"

namespace npsa {

class OrderManager {
public:
    explicit OrderManager(std::vector<Order> orders) : orders_(std::move(orders)) {
        for (std::size_t index = 0; index < orders_.size(); ++index) {
            if (orders_[index].id != static_cast<int>(index)) {
                throw std::invalid_argument("Order IDs must be contiguous vector indices");
            }
        }
    }

    [[nodiscard]] const std::vector<Order>& orders() const noexcept {
        return orders_;
    }

    [[nodiscard]] const Order& orderById(const int orderId) const {
        return orders_.at(static_cast<std::size_t>(orderId));
    }

private:
    std::vector<Order> orders_;
};

}  // namespace npsa
