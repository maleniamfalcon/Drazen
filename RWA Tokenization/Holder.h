//
//  Holder.h
//  RWA Tokenization
//
//  One registered investor.
//

#pragma once
#include "common.h"

struct Holder {
    std::string name;
    std::string id;
    std::string jurisdictionCode;
    bool KYCVerified = false;
    std::string wallet;             // Ethereum address; empty = none
    std::time_t lockupEndDate = 0;  // can't send tokens before this time
    std::string email;              // verified address for transfer receipts; empty = none
};
