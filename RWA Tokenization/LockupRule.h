//
//  LockupRule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/2/26.
//
//  The sender can't move tokens until their lock-up period has ended.
//

#pragma once
#include "common.h"
#include "ComplianceRule.h"

class LockupRule : public ComplianceRule {
public:
    RuleResult evaluate(const TransferContext& ctx) const override;
    std::string name() const override;
};
