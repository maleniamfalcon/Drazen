//
//  HolderRegistry.h
//  RWA Tokenization
//
//  Every registered holder, keyed by ID. New holders without an ID get one generated (A0001, A0002, ...).
//

#pragma once
#include "common.h"
#include "Holder.h"

class HolderRegistry {
public:
    bool contains(const std::string& HolderID) const;
    const std::map<std::string, Holder>& getHolders() const;

    int IdNum(int ID) { return newAccId; }
    int IdChar(char A) { return newaccCharforId; }

    // Adds the holder and returns its ID (generated if holder.id is empty).
    // Returns "" if the ID is already taken.
    std::string addHolder(Holder holder);

    // The stored holder (read-only), or nullptr if the ID isn't registered.
    const Holder* findHolder(const std::string& id) const;

    // Replaces an existing holder's data. False if the ID isn't registered.
    bool updateHolder(const Holder& holder);

    std::size_t size() const;

private:
    std::map<std::string, Holder> holders_;
    int newAccId = 1;               // next number to try for a generated ID
    char newaccCharforId = 'A';     // its letter prefix
};
