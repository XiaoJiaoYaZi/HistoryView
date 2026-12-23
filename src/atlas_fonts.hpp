#pragma once

#include <QCoreApplication>
#include <QDebug>
#include <QFontDatabase>
#include <QHash>
#include <QJsonArray>
#include <QString>

namespace AtlasFonts {

enum Face { Sans, Serif, Kai, Seal, Brush, Wei, Running, Cursive, Fangsong };

// Register only on the GUI thread. The application owns the fonts for its lifetime.
inline QString family(Face face) {
    static const char* const files[] = {
        "NotoSansCJKsc-Regular.otf", "NotoSerifCJKsc-Regular.otf", "LXGWWenKai-Regular.ttf",
        "JFZSKSealScript_V3.ttf", "MaShanZheng-Regular.ttf", "ZCOOLXiaoWei-Regular.ttf",
        "LongCang-Regular.ttf", "ZhiMangXing-Regular.ttf", "ZhuqueFangsong-Regular.ttf"
    };
    static QHash<int, QString> families;
    if (!families.contains(face)) {
        const auto path = QCoreApplication::applicationDirPath() + QStringLiteral("/history-fonts/")
                          + QString::fromLatin1(files[face]);
        const int id = QFontDatabase::addApplicationFont(path);
        const auto name = id < 0 ? QString() : QFontDatabase::applicationFontFamilies(id).value(0);
        if (name.isEmpty()) qWarning() << "Cannot register atlas font" << path;
        families.insert(face, name);
    }
    return families.value(face);
}

struct Profile {
    Face title;
    Face region;
    Face detail;
};

inline Profile profile(const QString& key, const QString& mode) {
    if (mode == QStringLiteral("modern")) return {Sans, Sans, Sans};
    if (mode == QStringLiteral("classic")) return {Kai, Kai, Kai};
    // Period-inspired display faces. Keep small labels in reading faces.
    static const QHash<QString, Profile> periods = {
        {QStringLiteral("zhanguo"), {Seal, Wei, Kai}},
        {QStringLiteral("qin"),     {Seal, Brush, Kai}},
        {QStringLiteral("xihan"),   {Wei, Brush, Kai}},
        {QStringLiteral("donghan"), {Brush, Wei, Kai}},
        {QStringLiteral("sanguo"),  {Wei, Kai, Kai}},
        {QStringLiteral("xijin"),   {Kai, Brush, Kai}},
        {QStringLiteral("dongjin"), {Running, Kai, Kai}},
        {QStringLiteral("nanbei"),  {Wei, Wei, Kai}},
        {QStringLiteral("sui"),     {Kai, Wei, Kai}},
        {QStringLiteral("tang"),    {Brush, Brush, Kai}},
        {QStringLiteral("wudai"),   {Cursive, Kai, Kai}},
        {QStringLiteral("beisong"), {Fangsong, Serif, Fangsong}},
        {QStringLiteral("nansong"), {Serif, Fangsong, Fangsong}},
        {QStringLiteral("yuan"),    {Running, Kai, Fangsong}},
        {QStringLiteral("ming"),    {Serif, Serif, Serif}},
        {QStringLiteral("qing"),    {Kai, Serif, Fangsong}},
        {QStringLiteral("roc"),     {Fangsong, Fangsong, Serif}},
        {QStringLiteral("prc"),     {Sans, Sans, Sans}},
    };
    return periods.value(key, Profile{Kai, Kai, Kai});
}

inline QJsonArray stack(Face face, const QString& fallback) {
    QJsonArray result;
    const auto primary = family(face);
    if (!primary.isEmpty() && primary != fallback) {
        // The hairlines of the bronze inscription face disappear at SDF resolution.
        result.append(face == Seal ? primary + QStringLiteral(" Bold") : primary);
    }
    if (face != Sans && face != Kai && face != Serif) {
        const auto kai = family(Kai);
        if (!kai.isEmpty() && kai != fallback) result.append(kai);
    }
    result.append(fallback);
    return result;
}

} // namespace AtlasFonts
