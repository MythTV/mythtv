#ifndef AICOMMDETECTOR_H
#define AICOMMDETECTOR_H

// C++ headers
#include <cstdint>
#include <ostream>
#include <utility>
#include <vector>

// Qt headers
#include <QChar>
#include <QDateTime>
#include <QString>

// MythTV headers
#include "libmythtv/programtypes.h"
#include "CommDetectorBase.h"
#include "Stage1Analyzer.h"

class MythCommFlagPlayer;

class AICommDetector : public CommDetectorBase
{
    Q_OBJECT

  public:
    AICommDetector(SkipType commDetectMethod,
                   bool showProgress,
                   bool fullSpeed,
                   MythCommFlagPlayer* player,
                   int chanid,
                   const QDateTime& startedAt,
                   const QDateTime& stopsAt,
                   const QDateTime& recordingStartedAt,
                   const QDateTime& recordingStopsAt,
                   bool useDB,
                   QString filename);

    ~AICommDetector() override = default;

    bool go() override;
    void GetCommercialBreakList(frm_dir_map_t &marks) override;
    void recordingFinished(long long totalFileSize) override;
    void requestCommBreakMapUpdate() override;
    void PrintFullMap(std::ostream &out,
                      const frm_dir_map_t *comm_breaks,
                      bool verbose) const override;
    uint64_t totalDecodedFrames() const { return m_totalDecodedFrames; }

  private:
    QString resolveInputFilename() const;
    static QString selectOpenVinoDevice(const QString &requested);
    static bool    probeInferenceBackends(const QString &requestedOvDevice,
                                          QString &selectedOvDevice);

    SkipType            m_commDetectMethod   {COMM_DETECT_AI};
    bool                m_showProgress       {false};
    bool                m_fullSpeed          {false};
    MythCommFlagPlayer *m_player             {nullptr};
    int                 m_chanid             {0};
    QDateTime           m_startedAt;
    QDateTime           m_stopsAt;
    QDateTime           m_recordingStartedAt;
    QDateTime           m_recordingStopsAt;
    bool                m_useDB              {false};
    QString             m_filename;

    bool                m_isRecording        {false};
    bool                m_sendBreakMapUpdate {false};
    long long           m_totalFileSize      {0};
    uint64_t            m_totalDecodedFrames {0};

    Stage1Analyzer              m_stage1;
    std::vector<CandidateBreak> m_candidates;
    frm_dir_map_t               m_breakMap;
};

#endif // AICOMMDETECTOR_H
