#ifndef RF_ANALYZER_H
#define RF_ANALYZER_H

#include <Analyzer.h>
#include "RFAnalyzerResults.h"
#include "RFSimulationDataGenerator.h"
#include <memory>

class RFAnalyzerSettings;

class ANALYZER_EXPORT RFAnalyzer : public Analyzer2
{
  public:
    RFAnalyzer();
    virtual ~RFAnalyzer();

    virtual void SetupResults();
    virtual void WorkerThread();

    virtual U32 GenerateSimulationData( U64 newest_sample_requested, U32 sample_rate,
                                        SimulationChannelDescriptor** simulation_channels );
    virtual U32 GetMinimumSampleRateHz();

    virtual const char* GetAnalyzerName() const;
    virtual bool NeedsRerun();

  protected: // vars
    std::unique_ptr<RFAnalyzerSettings> mSettings;
    std::unique_ptr<RFAnalyzerResults> mResults;
    AnalyzerChannelData* mRF;

    RFSimulationDataGenerator mSimulationDataGenerator;
    bool mSimulationInitilized;

    U32 mSampleRateHz;
};

extern "C" ANALYZER_EXPORT const char* __cdecl GetAnalyzerName();
extern "C" ANALYZER_EXPORT Analyzer* __cdecl CreateAnalyzer();
extern "C" ANALYZER_EXPORT void __cdecl DestroyAnalyzer( Analyzer* analyzer );

#endif // RF_ANALYZER_H
