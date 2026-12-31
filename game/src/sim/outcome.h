#pragma once

#include <set>
#include <string>

namespace opente::sim {

/// The same code as a pointer that lasts as long as the program, for one that
/// has been read back from storage.
inline const char* refusal_code(const std::string& code) {
    static std::set<std::string> codes;
    return codes.insert(code).first->c_str();
}

/// What came of something a family asked for.
class Outcome {
public:
    static Outcome done() { return {Kind::Done, nullptr}; }
    /// There was nothing to do it to, such as a building that is gone.
    static Outcome ignored() { return {Kind::Ignored, nullptr}; }
    /// The family is told why: `code` is a text key, `uist.mess.<code>` except
    /// for routes, where it is `rout.labl.<code>`.
    static Outcome refused(const char* code) { return {Kind::Refused, code}; }

    bool is_done() const { return kind_ == Kind::Done; }
    /// The code of why it was refused; null if it was not.
    const char* refusal() const { return code_; }

private:
    enum class Kind { Done, Ignored, Refused };
    Outcome(Kind kind, const char* code) : kind_(kind), code_(code) {}

    Kind kind_;
    const char* code_;
};

}  // namespace opente::sim
