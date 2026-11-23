#pragma once
#include "common.h"

struct Holder{
    std::string name;
    std::string id;
    std::string jurisdictionCode;
    bool KYCVerified = false;
    std::string wallet;
    std::time_t lockupEndDate = 0;
    std::string email;          // verified address for transfer receipts; empty = none
};

