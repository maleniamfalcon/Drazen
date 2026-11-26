//
//  JurisdictionRule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/29/26.
//
//  Both parties must be in a permitted jurisdiction (the 'allowed' country codes).
//

#pragma once
#include "common.h"
#include "ComplianceRule.h"
#include "HolderRegistry.h"
#include <set>

class JurisdictionRule : public ComplianceRule {
public:
    explicit JurisdictionRule(std::set<std::string> allowed);
    std::string name() const override;
    RuleResult evaluate(const TransferContext& ctx) const override;

private:
    std::set<std::string> allowed_;
};
