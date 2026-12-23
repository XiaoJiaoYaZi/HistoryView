#pragma once

#include <QCache>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QPair>
#include <QSize>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <functional>

class QTimer;
class QTextToSpeech;

// Historical-atlas controller. It owns the year/resolution state and produces
// the GeoJSON payloads that are pushed into the QML MapItem's sources.
class AtlasController final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString fontMode READ fontMode WRITE setFontMode NOTIFY fontModeChanged)
    Q_PROPERTY(int bodySize READ bodySize NOTIFY bodySizeChanged)
    Q_PROPERTY(QString uiFont READ uiFont CONSTANT)
    Q_PROPERTY(QString titleFont READ titleFont NOTIFY fontsChanged)
    Q_PROPERTY(QString detailFont READ detailFont NOTIFY fontsChanged)
    Q_PROPERTY(int year READ year WRITE setYear NOTIFY yearChanged)
    Q_PROPERTY(QString yearLabel READ yearLabel NOTIFY yearChanged)
    Q_PROPERTY(QString dynastyTitle READ dynastyTitle NOTIFY yearChanged)
    Q_PROPERTY(QString dynastySummary READ dynastySummary NOTIFY yearChanged)
    Q_PROPERTY(QString phaseOverview READ phaseOverview NOTIFY yearChanged)
    Q_PROPERTY(QString snapshotKey READ snapshotKey NOTIFY yearChanged)
    Q_PROPERTY(QString eraLabel READ eraLabel NOTIFY yearChanged)
    Q_PROPERTY(QString locale READ locale NOTIFY localeChanged)
    Q_PROPERTY(int minYear READ minYear CONSTANT)
    Q_PROPERTY(int maxYear READ maxYear CONSTANT)
    Q_PROPERTY(QString styleJson READ styleJson NOTIFY styleJsonChanged)
    Q_PROPERTY(bool hasTerrain READ hasTerrain CONSTANT)
    Q_PROPERTY(bool hasNeighbors READ hasNeighbors CONSTANT)
    Q_PROPERTY(bool hasModernProvinces READ hasModernProvinces CONSTANT)
    Q_PROPERTY(bool historicalBoundaries READ historicalBoundaries CONSTANT)
    Q_PROPERTY(QString attribution READ attribution CONSTANT)
    Q_PROPERTY(QString error READ error CONSTANT)
    Q_PROPERTY(double centerLatitude READ centerLatitude CONSTANT)
    Q_PROPERTY(double centerLongitude READ centerLongitude CONSTANT)
    Q_PROPERTY(double zoom READ zoom CONSTANT)
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)
    Q_PROPERTY(double playSpeed READ playSpeed NOTIFY playSpeedChanged)
    Q_PROPERTY(bool territoryOnly READ territoryOnly NOTIFY territoryOnlyChanged)
    Q_PROPERTY(QVariantList timelineBands READ timelineBands CONSTANT)
    Q_PROPERTY(QVariantList chronicleEvents READ chronicleEvents NOTIFY chronicleEventsChanged)
    Q_PROPERTY(QVariantMap activeMilestone READ activeMilestone NOTIFY activeMilestoneChanged)
    Q_PROPERTY(int activeMilestoneIndex READ activeMilestoneIndex NOTIFY activeMilestoneChanged)
    Q_PROPERTY(QVariantList legendItems READ legendItems NOTIFY yearChanged)
    Q_PROPERTY(QVariantMap legendMeta READ legendMeta NOTIFY legendMetaChanged)
    Q_PROPERTY(QString corridorFocus READ corridorFocus NOTIFY corridorFocusChanged)
    Q_PROPERTY(QVariantMap corridorFocusBounds READ corridorFocusBounds NOTIFY corridorFocusChanged)
    Q_PROPERTY(QVariantMap selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(QVariantMap selectionBounds READ selectionBounds NOTIFY selectionChanged)
    Q_PROPERTY(bool placeTraceActive READ placeTraceActive NOTIFY placeTraceChanged)
    Q_PROPERTY(QVariantMap placeTrace READ placeTrace NOTIFY placeTraceChanged)
    Q_PROPERTY(QVariantMap hoverInfo READ hoverInfo NOTIFY hoverInfoChanged)
    Q_PROPERTY(bool personActive READ personActive NOTIFY personChanged)
    Q_PROPERTY(QVariantMap personInfo READ personInfo NOTIFY personChanged)
    Q_PROPERTY(QVariantMap personBounds READ personBounds NOTIFY personChanged)
    Q_PROPERTY(QVariantMap personStop READ personStop NOTIFY personChanged)
    Q_PROPERTY(int personStopIndex READ personStopIndex NOTIFY personChanged)
    Q_PROPERTY(int personStopCount READ personStopCount NOTIFY personChanged)
    Q_PROPERTY(bool personPlaying READ personPlaying NOTIFY personPlayingChanged)
    Q_PROPERTY(int personRangeStart READ personRangeStart NOTIFY personChanged)
    Q_PROPERTY(int personRangeEnd READ personRangeEnd NOTIFY personChanged)
    Q_PROPERTY(bool quizActive READ quizActive NOTIFY quizChanged)
    Q_PROPERTY(bool quizFinished READ quizFinished NOTIFY quizChanged)
    Q_PROPERTY(bool quizAnswered READ quizAnswered NOTIFY quizChanged)
    Q_PROPERTY(bool quizDaily READ quizDaily NOTIFY quizChanged)
    Q_PROPERTY(QString quizMode READ quizMode NOTIFY quizChanged)
    Q_PROPERTY(QString quizFeedback READ quizFeedback NOTIFY quizChanged)
    Q_PROPERTY(QString quizTitle READ quizTitle NOTIFY quizChanged)
    Q_PROPERTY(int quizIndex READ quizIndex NOTIFY quizChanged)
    Q_PROPERTY(int quizCount READ quizCount NOTIFY quizChanged)
    Q_PROPERTY(int quizScore READ quizScore NOTIFY quizChanged)
    Q_PROPERTY(QVariantMap quizQuestion READ quizQuestion NOTIFY quizChanged)
    Q_PROPERTY(int dailyBestScore READ dailyBestScore NOTIFY quizChanged)
    Q_PROPERTY(QVariantList guqinTracks READ guqinTracks CONSTANT)
    Q_PROPERTY(bool guqinAvailable READ guqinAvailable CONSTANT)
    Q_PROPERTY(QVariantList topicList READ topicList NOTIFY topicListChanged)
    Q_PROPERTY(bool topicActive READ topicActive NOTIFY topicChanged)
    Q_PROPERTY(QVariantMap topicInfo READ topicInfo NOTIFY topicChanged)
    Q_PROPERTY(bool ttsAvailable READ ttsAvailable NOTIFY ttsChanged)
    Q_PROPERTY(bool ttsSpeaking READ ttsSpeaking NOTIFY ttsChanged)
    Q_PROPERTY(QVariantList personCompare READ personCompare NOTIFY personChanged)
    Q_PROPERTY(bool compareAdding READ compareAdding NOTIFY personChanged)
    Q_PROPERTY(QString lastPosterPath READ lastPosterPath NOTIFY posterChanged)

public:
    explicit AtlasController(QObject* parent = nullptr);

    void enableBundledFonts();
    QString fontMode() const { return fontMode_; }
    void setFontMode(const QString& mode);
    QString uiFont() const { return uiFont_; }
    QString titleFont() const {
        auto name = fontStack(QStringLiteral("history-polity-label")).first().toString();
        if (name.endsWith(QStringLiteral(" Bold"))) name.chop(5);
        return name;
    }
    QString detailFont() const { return fontStack(QStringLiteral("history-settlement-labels")).first().toString(); }
    int bodySize() const { return bodySize_; }
    Q_INVOKABLE void setViewportSize(int width, int height);
    bool load(const QString& dataDir, int year, const QSize& viewportSize, QString* error = nullptr);
    Q_INVOKABLE void setYear(int year);
    Q_INVOKABLE void stepYear(int delta);
    Q_INVOKABLE void setLayerVisible(const QString& layer, bool visible);
    Q_INVOKABLE void setLayerGroupVisible(const QString& group, bool visible);
    Q_INVOKABLE bool layerVisible(const QString& layer) const { return layerVisibility_.value(layer, true); }
    void applyEraLayerVisibility(bool resetReferences = true);
    Q_INVOKABLE void stepNode(int direction);
    Q_INVOKABLE void togglePlayback();
    Q_INVOKABLE void startPlayback();
    Q_INVOKABLE void stopPlayback();
    Q_INVOKABLE void cyclePlaySpeed();
    Q_INVOKABLE bool openMapResult(const QVariantMap& result);
    Q_INVOKABLE void selectFeatures(const QVariantList& hits);
    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE void hoverFeatures(const QVariantList& hits);
    Q_INVOKABLE void clearHover();
    Q_INVOKABLE void prepareMilestone(int index);
    Q_INVOKABLE void openMilestone(int index);
    Q_INVOKABLE void closeMilestone();
    Q_INVOKABLE void openNearestPlace(double latitude, double longitude);
    Q_INVOKABLE void openPlaceTraceAt(double latitude, double longitude);
    Q_INVOKABLE void openPlaceTraceFromSelection();
    Q_INVOKABLE void refreshPlaceTrace();
    Q_INVOKABLE void closePlaceTrace();
    Q_INVOKABLE void openPerson(const QString& key, int stopIndex = -1);
    Q_INVOKABLE void stepPerson(int direction);
    Q_INVOKABLE void closePerson();
    Q_INVOKABLE void togglePersonPlayback();
    Q_INVOKABLE void startQuiz(const QString& mode);
    Q_INVOKABLE void startDailyQuiz();
    Q_INVOKABLE void submitQuizGuess(double latitude, double longitude);
    Q_INVOKABLE void answerQuizOption(int option);
    Q_INVOKABLE void nextQuizQuestion();
    Q_INVOKABLE void closeQuiz();
    Q_INVOKABLE void openTopic(const QString& slug);
    Q_INVOKABLE void closeTopic();
    Q_INVOKABLE void speakCurrent();
    Q_INVOKABLE void stopSpeaking();
    Q_INVOKABLE QString shareText() const;
    Q_INVOKABLE bool copyShareText();
    Q_INVOKABLE void beginComparePerson();
    Q_INVOKABLE void addComparePerson(const QString& key);
    Q_INVOKABLE void removeComparePerson(const QString& key);
    Q_INVOKABLE QStringList affiliationLayers() const;
    Q_INVOKABLE QVariantMap legendBounds(const QString& group) const;
    Q_INVOKABLE void hoverLegend(const QString& title);
    Q_INVOKABLE void selectLegend(const QString& title);
    Q_INVOKABLE void toggleCorridorFocus(const QString& group);
    Q_INVOKABLE void clearCorridorFocus();
    Q_INVOKABLE void selectFeature(const QString& layer, const QString& title);
    Q_INVOKABLE QUrl nextPosterFileUrl();
    Q_INVOKABLE void setLocale(const QString& locale);
    Q_INVOKABLE void toggleLocale();
    Q_INVOKABLE QVariantList search(const QString& query, int limit = 30) const;

    int year() const { return year_; }
    QString yearLabel() const;
    QString dynastyTitle() const { return locale_ == QStringLiteral("en") ? dynastyTitleEn_ : dynastyTitle_; }
    QString dynastySummary() const { return locale_ == QStringLiteral("en") ? dynastySummaryEn_ : dynastySummary_; }
    QString phaseOverview() const { return phaseOverview_; }
    QString snapshotKey() const { return snapshotKey_; }
    QString eraLabel() const { return locale_ == QStringLiteral("en") ? eraLabelEn_ : eraLabel_; }
    QString locale() const { return locale_; }
    int minYear() const { return minYear_; }
    int maxYear() const { return maxYear_; }
    QString styleJson() const { return styleJson_; }
    bool hasTerrain() const { return hasTerrain_ || hasTerrainTiles_; }
    bool hasNeighbors() const { return !neighbors_.value("features").toArray().isEmpty(); }
    bool hasModernProvinces() const { return !modernProvinces_.value("features").toArray().isEmpty(); }
    bool historicalBoundaries() const { return manifest_.value("historicalBoundaries").toBool(true); }
    QString attribution() const { return attribution_; }
    QString error() const { return error_; }
    double centerLatitude() const { return centerLatitude_; }
    double centerLongitude() const { return centerLongitude_; }
    double zoom() const { return zoom_; }
    bool isPlaying() const { return playing_; }
    double playSpeed() const { return playSpeed_; }
    bool territoryOnly() const { return territoryOnly_; }
    QVariantList timelineBands() const { return timelineBands_; }
    QVariantList chronicleEvents() const { return chronicleEvents_; }
    QVariantMap activeMilestone() const { return activeMilestone_; }
    int activeMilestoneIndex() const { return activeMilestoneIndex_; }
    QVariantList legendItems() const { return legendItems_; }
    QVariantMap legendMeta() const { return legendMeta_; }
    QString corridorFocus() const { return corridorFocus_; }
    QVariantMap corridorFocusBounds() const { return corridorFocusBounds_; }
    QVariantMap selection() const { return selection_; }
    QVariantMap selectionBounds() const { return selectionBounds_; }
    bool placeTraceActive() const { return placeTraceActive_; }
    QVariantMap placeTrace() const { return placeTrace_; }
    QVariantMap hoverInfo() const { return hoverInfo_; }
    bool personActive() const { return personActive_; }
    QVariantMap personInfo() const { return personInfo_; }
    QVariantMap personStop() const;
    QVariantMap personBounds() const;
    int personStopIndex() const { return personStopIndex_; }
    int personStopCount() const { return static_cast<int>(personStops_.size()); }
    bool personPlaying() const { return personPlaying_; }
    int personRangeStart() const;
    int personRangeEnd() const;
    bool quizActive() const { return quizActive_; }
    bool quizFinished() const { return quizFinished_; }
    bool quizAnswered() const { return quizAnswered_; }
    bool quizDaily() const { return quizDaily_; }
    QString quizMode() const { return quizMode_; }
    QString quizFeedback() const { return locale_ == QStringLiteral("en") ? quizFeedbackEn_ : quizFeedback_; }
    QString quizTitle() const { return quizTitle_; }
    int quizIndex() const { return quizIndex_; }
    int quizCount() const { return static_cast<int>(quizQuestions_.size()); }
    int quizScore() const { return quizScore_; }
    int dailyBestScore() const;
    QVariantList guqinTracks() const { return guqinTracks_; }
    bool guqinAvailable() const { return guqinAvailable_; }
    QVariantMap quizQuestion() const;
    QVariantList topicList() const { return topicList_; }
    bool topicActive() const { return topicActive_; }
    QVariantMap topicInfo() const { return topicInfo_; }
    bool ttsAvailable() const;
    bool ttsSpeaking() const { return ttsSpeaking_; }
    QVariantList personCompare() const { return personCompare_; }
    bool compareAdding() const { return compareAdding_; }
    QString lastPosterPath() const { return lastPosterPath_; }

signals:
    void chronicleEventsChanged();
    void yearChanged();
    void fontModeChanged();
    void fontsChanged();
    void bodySizeChanged();
    void layerTextSizeChanged(const QString& id, int size);
    void layerFontChanged(const QString& id, const QVariantList& families);
    void legendMetaChanged();
    void corridorFocusChanged();
    void localeChanged();
    void styleJsonChanged();
    void sourceUpdated(const QString& id, const QVariantMap& params);
    void layerVisibilityChanged(const QString& layer, bool visible);
    void playingChanged();
    void playSpeedChanged();
    void territoryOnlyChanged();
    void selectionChanged();
    void placeTraceChanged();
    void hoverInfoChanged();
    void personChanged();
    void posterChanged();
    void personPlayingChanged();
    void quizChanged();
    void topicChanged();
    void topicListChanged();
    void ttsChanged();
    void activeMilestoneChanged();
    void milestoneOpened();

private:
    bool fail(const QString& message, QString* error);
    bool readJson(const QString& path, QJsonDocument* document, QByteArray* raw = nullptr);
    bool readLayer(const QString& name, QJsonObject* layer);
    bool resolveYear(int year, QJsonObject* dynasty, QJsonObject* phase, QString* snapKey);
    bool loadSnapshot(const QString& snapKey, QJsonObject* snapshot);
    bool applyYear(int year, bool flight = false);
    void buildStyleJson();
    void updateFonts();
    QJsonArray fontStack(const QString& layer) const;
    void buildTimeline();
    QPair<QString, QString> eventEnglish(const QJsonObject& p) const;
    QVariantList journeyLinks(const QJsonArray& keys) const;
    QVariantList relatedRecords(const QVariantMap& properties) const;
    void rebuildChronicleEvents();
    void refreshActiveMilestone();
    void rebuildLegend();
    void refreshCorridorSources();
    QVariantMap corridorBounds(const QString& group) const;
    QString corridorGroupForProperties(const QJsonObject& properties) const;
    QVector<QPair<int, bool>> autoplayStops() const;
    QVector<int> stepYears() const;
    void stepNodeInternal(int direction);
    void playTick();
    void updatePlayTimer();
    void updateEraLabel();
    QString eraLabelForYear(int year, bool english) const;
    void rebuildSelectionBounds();
    QVariantMap describeHit(const QVariantMap& properties) const;
    QVariantMap pickHit(const QVariantList& hits) const;
    QJsonObject highlightData(const QVariantMap& card) const;
    QJsonObject personOverlayData() const;
    void updatePersonOverlay();
    QJsonObject topicOverlayData() const;
    void updateTopicOverlay();
    void stepPersonInternal(int direction);
    void startPersonPlayback();
    void stopPersonPlayback();
    void personPlayTick();
    void updatePersonTimer();
    void buildQuizQuestions(const QString& mode);
    void beginQuiz(const QString& mode, bool daily, quint32 seed);
    QString quizResultTitle() const;
    void rebuildTopicList();
    QJsonObject personSession(const QString& key) const;
    void refreshPersonCompare();
    QJsonObject snapshotFeature(const QString& layer, const QString& title) const;
    void appendPlaceGenealogy(QVariantMap& card) const;
    void appendModernProvinces(QVariantMap& card) const;
    QJsonObject filtered(const QJsonObject& collection, const std::function<bool(const QJsonObject&)>& keep) const;
    QJsonObject snapshotData() const { return snapshot_; }
    QJsonObject labelData() const;
    QJsonObject ghostData() const;
    QJsonObject corridorsForYear(int year) const;
    QJsonObject indexedForYear(const QJsonObject& source, const QString& group, int year) const;
    QJsonObject mapRecord(const QString& group, int index, int year) const;
    QJsonObject milestonesForYear(int year) const;
    QJsonObject hydroForYear(const QJsonObject& source, int year) const;
    QVariantMap sourceParams(const QJsonObject& data) const;
    static QString formatYear(int year);

    QString dataDir_;
    int bodySize_ = 14;
    QHash<QString, int> labelSizes_;
    QString styleJson_;
    QJsonArray dynasties_;
    QJsonObject manifest_;
    QJsonObject corridors_;
    QJsonObject settlements_;
    QJsonObject evidence_;
    QJsonObject milestones_;
    QJsonObject neighbors_;
    QJsonObject hydroRivers_;
    QJsonObject hydroLakes_;
    QJsonObject hydroPaleo_;
    QJsonObject hydroLabels_;
    QJsonObject passes_;
    QJsonObject modernProvinces_;
    QJsonObject modernProvinceAreas_;
    QJsonObject modernProvinceLabels_;
    QJsonArray eraSpans_;
    QJsonArray eraPinyin_;
    QJsonArray placeGazetteer_;
    QJsonArray cityLore_;
    QJsonArray polityProfiles_;
    QJsonArray personProfiles_;
    QJsonObject milestoneSources_;
    QJsonObject passDetails_;
    QJsonArray placeEvents_;
    QJsonArray journeys_;
    QJsonArray personStops_;
    QVariantMap personInfo_;
    bool personActive_ = false;
    int personStopIndex_ = -1;
    struct Snapshot { QJsonObject object; QByteArray bytes; };
    QCache<QString, Snapshot> snapshotCache_{6};
    QByteArray snapshotBytes_;
    QHash<QString, QJsonObject> yearSources_;
    QTimer* sourceTimer_ = nullptr;
    QList<QPair<QString, QVariantMap>> pendingSources_;
    void submitYearSource(const QString&, const QVariantMap&);
    QJsonObject snapshot_;
    QJsonObject previousSnapshot_;
    QString snapshotKey_;
    QString previousSnapshotKey_;
    QString dynastyKey_;
    QString uiFont_;
    QString fontMode_ = QStringLiteral("historical");
    QHash<QString, QJsonArray> fontStacks_;
    QString dynastyTitle_;
    QString dynastyTitleEn_;
    QString dynastySummary_;
    QString dynastySummaryEn_;
    QString phaseOverview_;
    QString eraLabel_;
    QString eraLabelEn_;
    QString dynastySeat_;
    QString attribution_;
    QString error_;
    int year_ = 0;
    int minYear_ = -403;
    int maxYear_ = 2026;
    double centerLatitude_ = 35.0;
    double centerLongitude_ = 105.0;
    double zoom_ = 3.0;
    QHash<QString, bool> layerVisibility_;
    QVariantList timelineBands_;
    QVariantList chronicleEvents_;
    QVariantMap activeMilestone_;
    int activeMilestoneIndex_ = -1;
    int forcedMilestoneIndex_ = -1;
    int dismissedMilestoneYear_ = 0;
    int dismissedMilestoneIndex_ = -1;
    bool milestoneDismissed_ = false;
    QVariantList legendItems_;
    QVariantMap legendMeta_;
    QString corridorFocus_;
    QVariantMap corridorFocusBounds_;
    QVariantMap selection_;
    QVariantMap selectionBounds_;
    bool placeTraceActive_ = false;
    QVariantMap placeTrace_;
    QVariantMap hoverInfo_;
    QTimer* playTimer_ = nullptr;
    QTimer* personTimer_ = nullptr;
    bool playing_ = false;
    bool territoryOnly_ = false;
    double playSpeed_ = 1.0;
    int playHoldTicks_ = 0;
    bool personPlaying_ = false;
    QJsonArray quizQuestions_;
    QJsonArray topicPlaces_;
    QJsonObject quizQuestion_;
    bool quizActive_ = false;
    bool quizFinished_ = false;
    bool quizAnswered_ = false;
    bool quizDaily_ = false;
    quint32 quizSeed_ = 0;
    QString quizMode_;
    QString quizFeedback_;
    QString quizFeedbackEn_;
    QString quizTitle_;
    int quizIndex_ = -1;
    int quizScore_ = 0;
    QJsonArray topics_;
    QVariantList topicList_;
    QVariantMap topicInfo_;
    bool topicActive_ = false;
#ifdef MAPNATIVE_HISTORY_HAVE_TTS
    QTextToSpeech* speech_ = nullptr;
#endif
    bool ttsSpeaking_ = false;
    QJsonArray comparePeople_;
    QVariantList personCompare_;
    bool compareAdding_ = false;
    QString lastPosterPath_;
    QString locale_ = QStringLiteral("zh");
    QJsonObject enLocale_;
    QJsonObject namePinyin_;
    QJsonObject worldCountries_;
    bool hasTerrain_ = false;
    bool hasTerrainTiles_ = false;
    QVariantList guqinTracks_;
    bool guqinAvailable_ = false;
};
