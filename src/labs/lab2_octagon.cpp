#include "fdulang/octagon.hpp"

namespace fdulang {

void OctagonState::constrain(int x, int sx, int y, int sy, std::int64_t c) {
    const auto xi = index(x);
    if (sx != 1 && sx != -1)
        throw std::invalid_argument("sx must be +1 or -1");
    if (y != -1) {
        index(y);
        if (sy != 1 && sy != -1)
            throw std::invalid_argument("sy must be +1 or -1");
    }

    reset_widening();
    if (bottom_) return;

    if (y == x && sx == -sy) {
        if (c < 0) set_bottom();
        return;
    }

    auto signed_lower = [](int sign) {
        return sign == 1 ? integer_min : -integer_max;
    };
    auto signed_upper = [](int sign) {
        return sign == 1 ? integer_max : -integer_min;
    };
    auto lower = signed_lower(sx);
    auto upper = signed_upper(sx);
    if (y != -1) {
        lower += signed_lower(sy);
        upper += signed_upper(sy);
    }
    if (c < lower) {
        set_bottom();
        return;
    }
    if (c >= upper) return;

    const auto p = 2 * xi + (sx == 1 ? 0 : 1);
    if (y == -1) {
        add_difference(p, p ^ 1, 2 * c);
    } else {
        const auto q = 2 * index(y) + (sy == 1 ? 1 : 0);
        add_difference(p, q, c);
    }
    normalize();
}

void OctagonState::forget(int variable) {
    const auto v = index(variable);
    reset_widening();
    if (bottom_) return;

    for (std::size_t p = 0; p < width(); ++p) {
        for (std::size_t q = 0; q < width(); ++q) {
            if (p / 2 == v || q / 2 == v)
                dbm_[cell(p, q)] = DbmBound{};
        }
    }
    for (std::size_t p = 0; p < width(); ++p)
        dbm_[cell(p, p)] = DbmBound::finite(0);

    normalize();
}

void OctagonState::join_with(const AbstractState& other) {
    const auto& rhs = compatible(other);
    reset_widening();

    if (rhs.bottom_ || rhs.leq(*this)) return;
    if (bottom_) {
        dbm_ = rhs.dbm_;
        bottom_ = false;
        return;
    }

    for (std::size_t i = 0; i < dbm_.size(); ++i)
        dbm_[i] = bound_max(dbm_[i], rhs.dbm_[i]);

    normalize();
}

void OctagonState::assign(int target, NodeKind op, const Operand& left,
                          const Operand& right) {
    index(target);
    reset_widening();
    if (bottom_) return;

    const auto lhs = read(left);
    Interval result;

    switch (op) {
    case NodeKind::Copy:
        if (!left.is_constant) {
            affine_image(target, left.variable, 1, 0);
            return;
        }
        result = lhs;
        break;

    case NodeKind::Neg:
        if (!left.is_constant) {
            affine_image(target, left.variable, -1, 0);
            return;
        }
        result = {-lhs.upper, -lhs.lower};
        break;

    case NodeKind::Add:
        if (!left.is_constant && right.is_constant) {
            affine_image(target, left.variable, 1, right.constant);
            return;
        }
        if (left.is_constant && !right.is_constant) {
            affine_image(target, right.variable, 1, left.constant);
            return;
        }
        {
            const auto rhs = read(right);
            result = {lhs.lower + rhs.lower, lhs.upper + rhs.upper};
        }
        break;

    case NodeKind::Sub:
        if (!left.is_constant && right.is_constant) {
            affine_image(target, left.variable, 1,
                         -static_cast<std::int64_t>(right.constant));
            return;
        }
        if (left.is_constant && !right.is_constant) {
            affine_image(target, right.variable, -1, left.constant);
            return;
        }
        if (!left.is_constant && !right.is_constant &&
            left.variable == right.variable) {
            result = {0, 0};
        } else {
            const auto rhs = read(right);
            result = {lhs.lower - rhs.upper, lhs.upper - rhs.lower};
        }
        break;

    default:
        throw std::invalid_argument("unsupported assignment operation");
    }

    forget(target);
    add_interval(target, result);
}

void OctagonState::assume(const Node& branch, bool truth) {
    reset_widening();
    if (bottom_) return;

    const auto op = truth ? branch.comparison
                          : negate_compare(branch.comparison);

    auto apply = [](OctagonState& state, const LinearExpr& expression,
                    CompareOp comparison) {
        if (state.bottom_ || !expression.valid) return;

        if (comparison == CompareOp::Equal) {
            state.assume_inequality(expression, CompareOp::LessEqual);
            state.assume_inequality(expression, CompareOp::GreaterEqual);
        } else if (comparison == CompareOp::NotEqual) {
            auto less = state;
            auto greater = state;
            less.assume_inequality(expression, CompareOp::Less);
            greater.assume_inequality(expression, CompareOp::Greater);
            state = less;
            state.join_with(greater);
        } else {
            state.assume_inequality(expression, comparison);
        }
    };

    LinearExpr expression;
    auto add_operand = [&](const Operand& operand, int sign) {
        if (operand.is_constant) {
            expression.constant +=
                sign * static_cast<std::int64_t>(operand.constant);
        } else {
            auto& coefficient = expression.coefficients[operand.variable];
            coefficient += sign;
            if (coefficient == 0)
                expression.coefficients.erase(operand.variable);
        }
    };
    add_operand(branch.left, 1);
    add_operand(branch.right, -1);
    apply(*this, expression, op);

    if (!bottom_)
        apply(*this, branch.condition, op);
}

} // namespace fdulang
