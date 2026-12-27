#include "gameplay/anim_script.h"

#include <algorithm>
#include <utility>

namespace opente::gameplay {

namespace {
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_variable(char c) { return c >= 'a' && c <= 'z'; }
}  // namespace

AnimScript::AnimScript(std::string script, int frames, double now)
    : script_(std::move(script)), due_(now), frames_(std::max(frames, 1)) {
    finished_ = script_.empty();
}

void AnimScript::step(std::mt19937& random) {
    if (next_ * 3 + 2 >= script_.size()) {
        finished_ = true;
        return;
    }
    char op = script_[next_ * 3];
    const char first = script_[next_ * 3 + 1];
    const char second = script_[next_ * 3 + 2];
    ++next_;
    if (op == '`') return;  // names a register; nothing here reads it

    // The operand: digits, the second of which may instead name a variable.
    int operand = is_digit(first) ? first - '0' : 0;
    int scale = is_digit(first) ? 10 : 1;
    if (is_digit(second)) {
        operand = operand * 10 + (second - '0');
        scale *= 10;
    } else if (is_variable(second)) {
        operand += variable(second);
    }
    operand += digits_ * scale;  // preceded by any `_` digits
    if (op == '_') {
        digits_ = operand;
        return;
    }
    digits_ = 0;

    // A leading test takes the operation from the operand's first character.
    switch (op) {
        case '%':
            if (static_cast<int>(random() % 100) >= variable('c')) return;
            op = first;
            break;
        case '?':
            if (variable('a') == 0) return;
            op = first;
            break;
        case '!':
            if (variable('a') != 0) return;
            op = first;
            break;
        case '-':
            if (variable('a') >= 0) return;
            op = first;
            break;
        case '+':
            if (variable('a') <= 0) return;
            op = first;
            break;
        default: break;
    }

    if (is_variable(op)) {
        // A leading minus takes the amount away from the variable.
        if (first == '-') variable(op) -= operand;
        else variable(op) = operand;
        return;
    }
    switch (op) {
        case 'K': variable('a') = frames_; break;
        case 'T': due_ += operand; break;
        case 'D': due_ += static_cast<double>(variable('f')) * operand; break;
        case 'G': shown_ = variable('x'); break;
        case '>': next_ += static_cast<std::size_t>(operand); break;
        case '<':
            if (operand == 0 || static_cast<std::size_t>(operand) + 1 > next_) finished_ = true;
            else next_ -= static_cast<std::size_t>(operand) + 1;
            break;
        case '$': {
            int& x = variable('x');
            const int k = variable('k');
            if (operand == 7) x = x + 1 < k ? x + 1 : 0;          // next frame
            else if (operand == 4) x = x > 0 ? x - 1 : std::max(k - 1, 0);  // previous
            break;
        }
        default: break;
    }
}

int AnimScript::frame(double now, std::mt19937& random) {
    // The limit stops a script that never waits.
    for (int i = 0; i < 500 && !finished_ && due_ <= now; ++i) step(random);
    return std::clamp(shown_, 0, frames_ - 1);
}

}  // namespace opente::gameplay
