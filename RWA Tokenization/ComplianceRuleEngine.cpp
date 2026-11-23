

//  ComplianceRuleEngine.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.

#include "ComplianceRuleEngine.h"
//


void ComplianceEngine::addRule(std::unique_ptr<ComplianceRule> ruled) {
    rules_.push_back(std::move(ruled));
    
};

std::vector<RuleResult>  ComplianceEngine::evaluate(const TransferContext& ctx) const {
    std::vector<RuleResult> results;
    results.reserve(rules_.size());
    for (const auto& rule : rules_) {
        results.push_back(rule->evaluate(ctx));
    }
    return results;
    
}

bool ComplianceEngine::allPassed(const std::vector<RuleResult>& results) const {
    for(const auto& r : results) {
        if(!r.passed) {
            return false;
        }
    }

    return true;

};
