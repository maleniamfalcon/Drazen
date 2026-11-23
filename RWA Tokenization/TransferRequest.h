//
//  TransferRequest.h
//  RWA Tokenization
//
//  Created by Ubaid Khan on 10/15/26.
//

#pragma once
#include "common.h"

struct TransferRequest {
    std::string from;
    std::string to;
    uint64_t amount = 0;
    std::time_t requestTimestamp = time(0);
};
