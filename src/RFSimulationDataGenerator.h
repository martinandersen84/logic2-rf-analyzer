#ifndef RF_SIMULATION_DATA_GENERATOR
#define RF_SIMULATION_DATA_GENERATOR

#include <SimulationChannelDescriptor.h>

class RFAnalyzerSettings;

class RFSimulationDataGenerator
{
  public:
    RFSimulationDataGenerator();
    ~RFSimulationDataGenerator();

    void Initialize( U32 simulation_sample_rate, RFAnalyzerSettings* settings );
    U32 GenerateSimulationData( U64 newest_sample_requested, U32 sample_rate, SimulationChannelDescriptor** simulation_channels );

  protected:
    RFAnalyzerSettings* mSettings;
    U32 mSimulationSampleRateHz;

    void CreateBurst();
    void SendPulse( U32 high_us, U32 low_us );
    U32 UsToSamples( U32 us );

    SimulationChannelDescriptor mRFSimulationData;
};

#endif // RF_SIMULATION_DATA_GENERATOR
