#pragma once
#include "common.h"

//  ComplianceRuleEngine.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//

#include <memory>
#include <vector>
#include "ComplianceRule.h"

class ComplianceEngine {
public:
    void addRule(std::unique_ptr<ComplianceRule> ruled);
    
    std::vector<RuleResult> evaluate(const TransferContext& ctx) const;
    bool allPassed(const std::vector<RuleResult>& results) const;
    
private:
    std::vector<std::unique_ptr<ComplianceRule>> rules_;


};
