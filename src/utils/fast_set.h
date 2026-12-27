#pragma once
#include <algorithm>
#include <array>
#include <vector>
#include <cassert>

// keeps track of a set of elements from {0, 1, ... ,MaxValue-1}
template<int MaxValue>
class FastSet {
public:
    FastSet() {
        std::fill(index_.begin(), index_.end(), -1);
    }

    void add(int x) {
        assert (x < MaxValue);
        if (index_[x] != -1)
            return;

        index_[x] = data_.size();
        data_.push_back(x);
    }

    void remove(int x) {
        assert (x < MaxValue);
        if (index_[x] == -1)
            return;

        auto pos = index_[x];
        std::swap(data_.back(), data_[pos]);
        index_[data_[pos]] = pos;
        data_.pop_back();
        index_[x] = -1;
    }

    int sample(unsigned random) const {
        return data_[random % data_.size()];
    }

    std::vector<int> get() const {
        return data_;
    }

private:
    std::vector<int> data_;
    std::array<int, MaxValue> index_;
};
