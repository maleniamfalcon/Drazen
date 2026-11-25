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

    // Runs every rule and returns all their results; report.approved() is true if all passed.
    ComplianceReport evaluate(const TransferContext& ctx) const;

private:
    std::vector<std::unique_ptr<ComplianceRule>> rules_;


};
