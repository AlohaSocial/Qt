// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 03 §10 — one server in the Aloha Directory's servers.json. The list's
// signature says that the directory published it; the words in it are still
// strangers'. They are cut to a length a screen can hold, freed of characters
// that reorder text, and an address that is not plainly one is left out.

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <optional>

namespace aloha::models {

struct DirectoryServer {
    enum class SignUp { Open, Closed, Unavailable };
    enum class Places { Unknown, Plenty, Some, Few, Full };

    QString domain;
    QString name;
    QString description;
    QString about;           ///< the long description; several lines
    QStringList languages;   ///< codes, "de"
    QString hostedIn;        ///< country code, "DE"
    QString operatorName;
    int minimumAge = 0;      ///< 0: not said
    std::optional<QUrl> terms;
    std::optional<QUrl> privacy;
    SignUp signUp = SignUp::Closed;
    bool approval = false;
    Places places = Places::Unknown;
    bool bluesky = false;
    bool featured = false;
    double weight = 1;
    double balance = 1;

    /// Somebody new can get an account there now.
    [[nodiscard]] bool joinable() const
    {
        return signUp == SignUp::Open && places != Places::Full;
    }

    /// Nothing for an entry without a usable domain.
    [[nodiscard]] static std::optional<DirectoryServer> fromJson(const QJsonObject&);
};

/// The usable entries, each domain once.
[[nodiscard]] QList<DirectoryServer> directoryServers(const QJsonArray& entries);

/// The order they are shown in: those that can be joined, those that share
/// `language` ("de"), those the directory features, its weights, the name.
void sortForReader(QList<DirectoryServer>& servers, const QString& language);

/// A host name and nothing else: no scheme, port, path, address in numbers
/// or character outside ASCII. In lower case; empty where it is none.
[[nodiscard]] QString plainHostName(const QString& text);

/// An https address with a host and no user name in it.
[[nodiscard]] std::optional<QUrl> httpsAddress(const QString& text);

}  // namespace aloha::models
