//
//  HolderRegistry.cpp
//  RWA Tokenization
//

#include "HolderRegistry.h"

const std::map<std::string, Holder>& HolderRegistry::getHolders() const {
    return holders_;
}

bool HolderRegistry::contains(const std::string& HolderID) const {
    return holders_.count(HolderID) > 0;
}

std::string HolderRegistry::addHolder(Holder holder) {
    bool generated = false;
    if (holder.id.empty()) {
        // Keep generating until we find an ID nobody has yet (holders loaded
        // from the database may already own A0001, A0002, ...).
        while (true) {
            if (newAccId > 5000) {              // A5000 is the last; move on to B0001
                newaccCharforId++;
                newAccId = 1;
            }
            if (newaccCharforId > 'Z') {        // past Z: wrap back to A
                newaccCharforId = 'A';
            }
            std::ostringstream padID;
            padID << newaccCharforId << std::setw(4) << std::setfill('0') << newAccId;   // e.g. A0001
            holder.id = padID.str();
            if (!contains(holder.id)) break;    // free ID found
            newAccId++;                         // taken, try the next one
        }
        generated = true;
    }

    auto result = holders_.insert({holder.id, holder});
    if (!result.second) {                       // ID already registered
        return "";
    }
    if (generated) {                            // the next generated ID starts after this one
        newAccId++;
    }
    return holder.id;
}

const Holder* HolderRegistry::findHolder(const std::string& id) const {
    auto it = holders_.find(id);
    if (it == holders_.end()) {
        return nullptr;
    }
    return &it->second;
}

bool HolderRegistry::updateHolder(const Holder& holder) {
    auto it = holders_.find(holder.id);
    if (it == holders_.end()) {
        return false;
    }
    it->second = holder;
    return true;
}

std::size_t HolderRegistry::size() const {
    return holders_.size();
}
