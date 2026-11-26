//
//  OwnershipCapRule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/3/26.
//
//  No holder may own more than capBps (basis points: 2500 = 25%) of the asset's max supply.
//

#pragma once
#include "common.h"
#include "ComplianceRule.h"

class OwnershipCapRule : public ComplianceRule {
public:
    explicit OwnershipCapRule(std::uint32_t capBps);
    RuleResult evaluate(const TransferContext& ctx) const override;
    std::string name() const override;

private:
    std::uint32_t capBps_;
};
