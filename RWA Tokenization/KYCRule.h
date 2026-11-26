//
//  KYCRule.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/20/26.
//
//  Both the sender and the receiver must be KYC-verified.
//

#pragma once
#include "common.h"
#include "ComplianceRule.h"

class KYCRule : public ComplianceRule {
public:
    RuleResult evaluate(const TransferContext& ctx) const override;
    std::string name() const override;
};
