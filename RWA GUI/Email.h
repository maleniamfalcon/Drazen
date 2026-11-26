//
//  Email.h
//  RWA GUI
//
//  Created by Ubaid Khan on 11/17/26.
//
//  Sends email through Gmail: verification codes, and receipts when a transfer settles or is rejected.
//  Settings come from the RWA_GMAIL_USER and RWA_GMAIL_APP_PASSWORD environment variables.
//

#pragma once
#include <mutex>
#include <string>

class Notifier {
public:
    Notifier();                                  // reads the two environment variables

    bool isConfigured() const;                   // true if both variables were found
    const std::string& sender() const { return from_; }

    void setRecipient(const std::string& address) { to_ = address; }
    const std::string& recipient() const { return to_; }

    void setEnabled(bool on) { enabled_ = on; }
    bool enabled() const { return enabled_; }

    // Sends in the background, so the window doesn't freeze for the 1-3 seconds
    // Gmail takes. The result shows up in lastStatus() when it's done.
    void sendAsync(const std::string& subject, const std::string& body);

    // Same, but to a specific address (verification codes, per-holder receipts).
    void sendAsyncTo(const std::string& to, const std::string& subject, const std::string& body);

    // Sends and waits. Returns true on success; on failure, 'error' says why.
    bool sendNow(const std::string& subject, const std::string& body, std::string& error) const;

    // "Sent at 14:02:11 to …", "Sending…", or the last error. Safe to call every frame.
    std::string lastStatus() const;
    bool lastSucceeded() const;

private:
    // Does the actual send to one address (the background thread gets its own copy of the address).
    bool sendTo(const std::string& to, const std::string& subject, const std::string& body, std::string& error) const;

    std::string from_;
    std::string password_;
    std::string to_;
    bool enabled_ = false;

    mutable std::mutex mutex_;                   // guards the two fields below (written by the background thread)
    std::string status_;
    bool lastOk_ = false;
};
