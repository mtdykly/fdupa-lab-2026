#include "fdulang/lab3.hpp"

namespace fdulang {

CallString next_context(const CallString& caller, int call_site, std::size_t k) {
    if (k == 0) return {};

    CallString result = caller;
    result.push_back(call_site);
    if (result.size() > k) {
        result.erase(result.begin(), result.end() - k);
    }
    return result;
}

std::unique_ptr<AbstractState> bind_call_arguments(
    const AbstractState& caller, const Node& call, const FunctionCfg& callee,
    const DomainFactory& /*domain*/) {
    auto arguments = caller.remap(call.arguments);
    return arguments->embed(callee.variables.size(), callee.parameters);
}

std::unique_ptr<AbstractState> join_call_entry(
    const AbstractState& current, const AbstractState& incoming,
    const DomainFactory& /*domain*/, std::size_t /*dimensions*/) {
    auto entry = current.clone();
    entry->join_with(incoming);
    return entry;
}

std::unique_ptr<AbstractState> join_return_summary(
    const AbstractState& current, const AbstractState& incoming,
    const DomainFactory& /*domain*/) {
    auto summary = current.clone();
    summary->join_with(incoming);
    return summary;
}

} // namespace fdulang