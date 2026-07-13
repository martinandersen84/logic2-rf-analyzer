/*
 * Generates a simulated RF signal to test the analyzer without hardware
 * (in Logic 2 using demo mode).
 *
 * Emits bursts of 4 frames [SYNC + 24 bits] with the code:
 *   Lo = 0x12, Mi = 0x34, Hi = 0x56  (rf_library convention, first bit = LSB)
 * and a pause between bursts, like a real remote control would.
 *
 * Timings taken from rf_tx.c in rf_library:
 *   short pulse = 382 us, long pulse = 1149 us, sync low = 11904 us
 */

#include "RFSimulationDataGenerator.h"
#include "RFAnalyzerSettings.h"
#include <AnalyzerHelpers.h>

// timings in us (from rf_tx.c)
#define T_SHORT 382
#define T_LONG 1149
#define T_SYNC_LOW 11904
#define T_BURST_PAUSE 60000 // pause between frame bursts

#define SIMULATED_CODE 0x563412 // bit i of this value = received bit i (Lo=0x12, Mi=0x34, Hi=0x56)
#define FRAMES_PER_BURST 4

RFSimulationDataGenerator::RFSimulationDataGenerator()
{
}

RFSimulationDataGenerator::~RFSimulationDataGenerator()
{
}

void RFSimulationDataGenerator::Initialize( U32 simulation_sample_rate, RFAnalyzerSettings* settings )
{
    mSimulationSampleRateHz = simulation_sample_rate;
    mSettings = settings;

    mRFSimulationData.SetChannel( mSettings->mInputChannel );
    mRFSimulationData.SetSampleRate( simulation_sample_rate );
    mRFSimulationData.SetInitialBitState( BIT_LOW );

    // a bit of initial silence
    mRFSimulationData.Advance( UsToSamples( 20000 ) );
}

U32 RFSimulationDataGenerator::UsToSamples( U32 us )
{
    return ( U32 )( ( ( U64 )us * mSimulationSampleRateHz ) / 1000000 );
}

void RFSimulationDataGenerator::SendPulse( U32 high_us, U32 low_us )
{
    // the signal is LOW; generate the high part and then the low part
    mRFSimulationData.Transition(); // LOW -> HIGH
    mRFSimulationData.Advance( UsToSamples( high_us ) );
    mRFSimulationData.Transition(); // HIGH -> LOW
    mRFSimulationData.Advance( UsToSamples( low_us ) );
}

void RFSimulationDataGenerator::CreateBurst()
{
    for( U32 frame = 0; frame < FRAMES_PER_BURST; frame++ )
    {
        // SYNC at the start of each frame (like learning-code remotes)
        SendPulse( T_SHORT, T_SYNC_LOW );

        // 24 data bits
        for( U32 i = 0; i < 24; i++ )
        {
            if( ( SIMULATED_CODE >> i ) & 1 )
                SendPulse( T_LONG, T_SHORT ); // ONE: duty 75%
            else
                SendPulse( T_SHORT, T_LONG ); // ZERO: duty 25%
        }
    }

    // pause between bursts
    mRFSimulationData.Advance( UsToSamples( T_BURST_PAUSE ) );
}

U32 RFSimulationDataGenerator::GenerateSimulationData( U64 largest_sample_requested, U32 sample_rate,
                                                       SimulationChannelDescriptor** simulation_channels )
{
    U64 adjusted_largest_sample_requested =
        AnalyzerHelpers::AdjustSimulationTargetSample( largest_sample_requested, sample_rate, mSimulationSampleRateHz );

    while( mRFSimulationData.GetCurrentSampleNumber() < adjusted_largest_sample_requested )
    {
        CreateBurst();
    }

    *simulation_channels = &mRFSimulationData;
    return 1;
}
