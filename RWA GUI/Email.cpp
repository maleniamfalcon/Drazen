//
//  Email.cpp
//  RWA Tokenization
//
//  Created by Ubaid Khan on 11/17/26.
//
//
//  Notifier.cpp
//  RWA GUI
//
//  How sending an email works (SMTP):
//    1. connect to smtp.gmail.com on port 465 with encryption (smtps://)
//    2. log in with the Gmail address + app password
//    3. say who it's from and who it's to
//    4. upload the message: a few header lines, a blank line, then the body
//
#include "Email.h"
#include <curl/curl.h>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

namespace {

// libcurl asks for the message in pieces through this function.
struct Upload {
    std::string text;
    size_t sent = 0;
};

size_t readMessage(char* buffer, size_t size, size_t count, void* userdata) {
    Upload* up = static_cast<Upload*>(userdata);
    size_t room = size * count;
    size_t left = up->text.size() - up->sent;
    size_t n = left < room ? left : room;
    std::memcpy(buffer, up->text.data() + up->sent, n);
    up->sent += n;
    return n;                                    // 0 tells libcurl the message is finished
}

std::string timeNow(const char* format) {
    std::time_t t = std::time(nullptr);
    char out[64];
    std::strftime(out, sizeof(out), format, std::localtime(&t));
    return out;
}

} // namespace

Notifier::Notifier() {
    const char* user = std::getenv("RWA_GMAIL_USER");
    const char* pass = std::getenv("RWA_GMAIL_APP_PASSWORD");
    if (user) from_ = user;
    if (pass) for (const char* p = pass; *p; ++p) if (*p != ' ') password_ += *p;
    to_ = from_;                                 // default: email yourself
    enabled_ = isConfigured();                   // receipts on by default once Gmail is set up
    if (!isConfigured())
        status_ = "Error: Email not registered";
    else if (password_.size() != 16)             // 16 letters
        status_ = "Error: Incorrect password";
    else
        status_ = "Ready.";
}

bool Notifier::isConfigured() const {
    return !from_.empty() && !password_.empty();
}

bool Notifier::sendNow(const std::string& subject, const std::string& body, std::string& error) const {
    return sendTo(to_, subject, body, error);
}

bool Notifier::sendTo(const std::string& to, const std::string& subject, const std::string& body, std::string& error) const {
    if (!isConfigured()) { error = "Error: Try Again"; return false; }
    
    if (to.empty())      { error = "No recipient address.";                  return false; }
    // A line break in a header would let someone add their own headers (e.g. a hidden Bcc).
        auto hasLineBreak = [](const std::string& s) { return s.find_first_of("\r\n") != std::string::npos; };
        if (hasLineBreak(to) || hasLineBreak(subject)) { error = "Address or subject contains a line break."; return false; }

    // The message: headers, a blank line, then the body. Email lines end with \r\n.
    Upload up;
    up.text = "Date: " + timeNow("%a, %d %b %Y %H:%M:%S %z") + "\r\n"
              "To: <" + to + ">\r\n"
              "From: RWA Compliance Engine <" + from_ + ">\r\n"
              "Subject: " + subject + "\r\n"
              "\r\n";
    // \r\n on every body line, as email requires.
    std::string line;
    for (char ch : body) {
        if (ch == '\n') { up.text += line + "\r\n"; line.clear(); }
        else            { line += ch; }
    }
    if (!line.empty()) up.text += line + "\r\n";

    CURL* curl = curl_easy_init();
    if (!curl) { error = "Could not start libcurl."; return false; }

    std::string fromAngle = "<" + from_ + ">";
    struct curl_slist* recipients = nullptr;
    recipients = curl_slist_append(recipients, ("<" + to + ">").c_str());

    curl_easy_setopt(curl, CURLOPT_URL, "smtps://smtp.gmail.com:465");   // 1. encrypted connection
    curl_easy_setopt(curl, CURLOPT_USE_SSL, static_cast<long>(CURLUSESSL_ALL));
    curl_easy_setopt(curl, CURLOPT_USERNAME, from_.c_str());              // 2. log in
    curl_easy_setopt(curl, CURLOPT_PASSWORD, password_.c_str());
    curl_easy_setopt(curl, CURLOPT_MAIL_FROM, fromAngle.c_str());         // 3. from / to
    curl_easy_setopt(curl, CURLOPT_MAIL_RCPT, recipients);
    curl_easy_setopt(curl, CURLOPT_READFUNCTION, readMessage);            // 4. the message
    curl_easy_setopt(curl, CURLOPT_READDATA, &up);
    curl_easy_setopt(curl, CURLOPT_UPLOAD, 1L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);                         // give up after 20 s

    CURLcode result = curl_easy_perform(curl);

    curl_slist_free_all(recipients);
    curl_easy_cleanup(curl);

    if (result != CURLE_OK) {
        error = curl_easy_strerror(result);
        if (result == CURLE_LOGIN_DENIED)
            error += " - Gmail refused the login. RWA_GMAIL_APP_PASSWORD must be a 16-letter app password "
                     "(myaccount.google.com/apppasswords), not your normal Gmail password, "
                     "and RWA_GMAIL_USER must be the same Gmail account.";
        return false;
    }
    return true;
}

void Notifier::sendAsync(const std::string& subject, const std::string& body) {
    sendAsyncTo(to_, subject, body);             // to_ is copied: the GUI may change it while we send
}

void Notifier::sendAsyncTo(const std::string& to, const std::string& subject, const std::string& body) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_ = "Sending to " + to + "...";
    }
    // A separate thread does the slow network part. 'this' must outlive it:
    // the Notifier is created once in main() and lives until the app quits.
    std::thread([this, to, subject, body]() {
        std::string error;
        bool ok = sendTo(to, subject, body, error);
        std::lock_guard<std::mutex> lock(mutex_);
        lastOk_ = ok;
        status_ = ok ? "Sent at " + timeNow("%H:%M:%S") + " to " + to
                     : "Failed: " + error;
    }).detach();
}

std::string Notifier::lastStatus() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return status_;
}

bool Notifier::lastSucceeded() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lastOk_;
}

