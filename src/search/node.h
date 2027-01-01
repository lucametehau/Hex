#pragma once
#include <cstddef>

template<typename Move>
class Node {
public:
    Node() = default;
    Node(std::size_t parent_index, Move move, float policy = 0.0f)
        : parent_index_(parent_index), move_(move), policy_(policy), num_children_(0) {
        visits_ = wins_ = 0;
        visits_amaf_ = wins_amaf_ = 0;
    }

    std::size_t get_parent() const {
        return parent_index_;
    }

    bool is_expanded() const {
        return num_children_;
    }

    Move get_move() const {
        return move_;
    }

    float get_policy() const {
        return policy_;
    }

    void add_first_child(const std::size_t idx) {
        first_children_index_ = idx;
    }

    void add_child() {
        num_children_++;
    }

    std::size_t size() const {
        return num_children_;
    }

    std::size_t at(const std::size_t idx) const {
        return first_children_index_ + idx;
    }

    float get_wins() const {
        return wins_;
    }

    std::size_t get_visits() const {
        return visits_;
    }

    float get_wins_amaf() const {
        return wins_amaf_;
    }

    std::size_t get_visits_amaf() const {
        return visits_amaf_;
    }

    void update_stats(const float score) {
        visits_++;
        wins_ += score;
    }

    void update_amaf_stats(const float score) {
        visits_amaf_++;
        wins_amaf_ += score;
    }

private:
    float wins_;
    std::size_t visits_;
    float wins_amaf_;
    std::size_t visits_amaf_;

    std::size_t parent_index_;
    Move move_;
    float policy_;

    // we assume that the children are consecutive indices
    std::size_t first_children_index_;
    std::size_t num_children_;
};
