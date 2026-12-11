#include "core/AppIdentity.h"

#include "core/JavaApps.h"

#include <QHash>
#include <QStringList>

namespace rostrum {

QString AppKey::toString() const
{
    return matchKeyName(key) + QLatin1Char(':') + match;
}

AppKey AppKey::fromString(const QString &s)
{
    const auto colon = s.indexOf(QLatin1Char(':'));
    AppKey k;
    if (colon <= 0) {
        k.match = s;
        return k;
    }
    k.key = matchKeyFromString(s.left(colon)).value_or(MatchKey::Name);
    k.match = s.mid(colon + 1);
    return k;
}

QString cleanBinary(const QString &binary)
{
    QString b = binary.trimmed();
    if (b.endsWith(QLatin1String(" (deleted)"))) {
        b.chop(int(qstrlen(" (deleted)")));
    }
    const auto slash = b.lastIndexOf(QLatin1Char('/'));
    if (slash >= 0) {
        b = b.mid(slash + 1);
    }
    return b;
}

bool isGenericAppName(const QString &name)
{
    const QString n = name.trimmed();
    if (n.isEmpty()) {
        return true;
    }
    static const QStringList exact = {
        QStringLiteral("WEBRTC VoiceEngine"), QStringLiteral("Chromium"),       QStringLiteral("Chromium input"),
        QStringLiteral("Chrome"),             QStringLiteral("audio stream"),   QStringLiteral("AudioStream"),
        QStringLiteral("playback"),           QStringLiteral("Playback"),       QStringLiteral("SDL Application"),
        QStringLiteral("OpenAL Soft"),        QStringLiteral("ALSA plug-in"),   QStringLiteral("PipeWire ALSA"),
        QStringLiteral("wine-preloader"),     QStringLiteral("wine64-preloader"),
    };
    if (exact.contains(n, Qt::CaseInsensitive)) {
        return true;
    }
    return n.startsWith(QLatin1String("ALSA plug-in [")) || n.startsWith(QLatin1String("PipeWire ALSA ["));
}

namespace {

QString prettyBinary(const QString &binary, bool *isKnown = nullptr)
{
    static const QHash<QString, QString> known = {
        {QStringLiteral("discord"), QStringLiteral("Discord")},
        {QStringLiteral("discordcanary"), QStringLiteral("Discord Canary")},
        {QStringLiteral("discordptb"), QStringLiteral("Discord PTB")},
        {QStringLiteral("vesktop"), QStringLiteral("Vesktop")},
        {QStringLiteral("electron"), QStringLiteral("Electron app")},
        {QStringLiteral("firefox"), QStringLiteral("Firefox")},
        {QStringLiteral("firefox-bin"), QStringLiteral("Firefox")},
        {QStringLiteral("chrome"), QStringLiteral("Google Chrome")},
        {QStringLiteral("chromium"), QStringLiteral("Chromium")},
        {QStringLiteral("brave"), QStringLiteral("Brave")},
        {QStringLiteral("spotify"), QStringLiteral("Spotify")},
        {QStringLiteral("steam"), QStringLiteral("Steam")},
        {QStringLiteral("obs"), QStringLiteral("OBS Studio")},
    };
    const QString lower = binary.toLower();
    if (auto it = known.constFind(lower); it != known.cend()) {
        if (isKnown) {
            *isKnown = true;
        }
        return it.value();
    }
    if (isKnown) {
        *isKnown = false;
    }
    QString out = binary;
    if (!out.isEmpty()) {
        out[0] = out.at(0).toUpper();
    }
    return out;
}

} // namespace

AppIdentity identify(const StreamProps &props)
{
    AppIdentity id;
    id.binary = cleanBinary(props.binary);
    const QString name = props.appName.trimmed();
    // OpenAL Soft names a Java app's stream "java", after the process. Once the program it runs is
    // known that is no name; without one (a recording stream) it stays the key it always was.
    const bool javaProcessName = !props.javaProgram.isEmpty() && isJavaBinary(props.binary) && isJavaBinary(name);
    if (!isGenericAppName(name) && !javaProcessName) {
        id.displayName = name;
        id.key = {MatchKey::Name, name};
        return id;
    }
    if (!props.javaProgram.isEmpty()) {
        const auto known = knownJavaApp(props.javaProgram);
        id.displayName = known ? known->name : QStringLiteral("Java");
        id.key = {MatchKey::Java, props.javaProgram};
        id.javaProgram = props.javaProgram;
        id.javaRaw = props.javaRaw;
        id.unnamed = !known;
        return id;
    }
    if (!id.binary.isEmpty()) {
        // A generic name ("ALSA plug-in [wine64-preloader]") is no name, unless the binary alone
        // says which app it is.
        bool known = false;
        id.displayName = prettyBinary(id.binary, &known);
        id.key = {MatchKey::Binary, id.binary};
        id.unnamed = !known;
        return id;
    }
    id.unnamed = true;
    id.displayName = !props.mediaName.isEmpty() ? props.mediaName
                     : !name.isEmpty()          ? name
                                                : props.nodeName;
    id.key = {MatchKey::Name, !name.isEmpty() ? name : id.displayName};
    return id;
}

QStringList chatLoopKeys(const AppIdentity &id)
{
    QStringList keys;
    if (!id.key.isValid()) {
        return keys;
    }
    keys.append(id.key.toString());
    // Known binary with a generic stream name (WEBRTC VoiceEngine, OpenAL Soft, …): playback
    // usually keys on the pretty app name, so register that name too.
    if (id.key.key == MatchKey::Binary && !id.unnamed && !id.displayName.isEmpty()) {
        const AppKey asName{MatchKey::Name, id.displayName};
        const QString nameKey = asName.toString();
        if (!keys.contains(nameKey)) {
            keys.append(nameKey);
        }
    }
    return keys;
}

bool ruleMatches(const AppRule &rule, const StreamProps &props)
{
    if (rule.match.isEmpty()) {
        return false;
    }
    if (rule.key == MatchKey::Name) {
        if (rule.match.compare(props.appName.trimmed(), Qt::CaseInsensitive) == 0) {
            return true;
        }
        // An app with no name and no binary is known by its stream's name, and its rule is
        // written with that. Rule fragments cannot match it, so Rostrum moves it once it plays.
        if (!props.appName.trimmed().isEmpty() || !cleanBinary(props.binary).isEmpty()) {
            return false;
        }
        const AppIdentity id = identify(props);
        return id.key.key == MatchKey::Name && rule.match.compare(id.key.match, Qt::CaseInsensitive) == 0;
    }
    if (rule.key == MatchKey::Java) {
        // The stream stores the rule match (a known name, or the raw program). A rule typed as a
        // known main class still matches after that normalisation.
        return !props.javaProgram.isEmpty() &&
               javaRuleMatch(rule.match).compare(props.javaProgram, Qt::CaseInsensitive) == 0;
    }
    return rule.match.compare(cleanBinary(props.binary), Qt::CaseInsensitive) == 0;
}

int matchRule(const QList<AppRule> &rules, const StreamProps &props)
{
    for (const MatchKey key : {MatchKey::Name, MatchKey::Java, MatchKey::Binary}) {
        for (int i = 0; i < rules.size(); ++i) {
            if (rules.at(i).key == key && ruleMatches(rules.at(i), props)) {
                return i;
            }
        }
    }
    return -1;
}

} // namespace rostrum
