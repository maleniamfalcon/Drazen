

//  ComplianceRuleEngine.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.

#include "ComplianceRuleEngine.h"
//


void ComplianceEngine::addRule(std::unique_ptr<ComplianceRule> ruled) {
    rules_.push_back(std::move(ruled));
}

ComplianceReport ComplianceEngine::evaluate(const TransferContext& ctx) const {
    ComplianceReport report;
    report.results.reserve(rules_.size());
    for (const auto& rule : rules_) {
        report.results.push_back(rule->evaluate(ctx));
    }
    return report;
}

// True only if every rule passed (and also when there are no rules).
bool ComplianceReport::approved() const {
    return std::all_of(results.begin(), results.end(), [](const RuleResult& r) { return r.passed; });
}

// Just the rules that failed, e.g. for a rejection email.
std::vector<RuleResult> ComplianceReport::failures() const {
    std::vector<RuleResult> failed;
    for (const auto& r : results) {
        if (!r.passed) failed.push_back(r);
    }
    return failed;
}
