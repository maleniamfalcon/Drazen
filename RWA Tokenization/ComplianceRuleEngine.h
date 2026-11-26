//
//  ComplianceRuleEngine.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 9/24/26.
//
//  Holds the active compliance rules and runs all of them against a transfer.
//

#pragma once
#include "common.h"
#include "ComplianceRule.h"
#include <memory>

class ComplianceEngine {
public:
    void addRule(std::unique_ptr<ComplianceRule> rule);

    // Runs every rule and returns all their results; report.approved() is true if all passed.
    ComplianceReport evaluate(const TransferContext& ctx) const;

private:
    std::vector<std::unique_ptr<ComplianceRule>> rules_;
};
