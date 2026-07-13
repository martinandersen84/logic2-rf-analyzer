/*
 * RF analyzer tests using the AnalyzerSDK test harness.
 *
 * Generates a simulated signal with the real rf_tx.c timings
 * (short pulse 382us, long 1149us, sync low 11904us) and verifies that the
 * analyzer decodes the same bytes rf_library would.
 */

#include "TestInstance.h"
#include "MockChannelData.h"
#include "MockResults.h"
#include "MockSettings.h"
#include "TestMacros.h"

#include "RFAnalyzerResults.h"
#include "RFAnalyzerSettings.h"

#include <vector>

using namespace AnalyzerTest;

namespace
{

const double US = 1e-6;
const U64 SAMPLE_RATE = 500000; // 500 kHz

const U32 CODE = 0x563412; // Lo=0x12, Mi=0x34, Hi=0x56 (rf_library convention)

const char* ANALYZER_NAME = "RF 24 bits + Sync (EV1527/PT2260)";

// appends a complete frame (sync + 24 bits) to the interval list.
// intervals alternate state starting with the high part of the sync.
void AppendFrame( std::vector<double>& intervals, U32 code )
{
    // SYNC
    intervals.push_back( 382 * US );
    intervals.push_back( 11904 * US );

    // 24 bits, bit i of the code is received bit i
    for( int i = 0; i < 24; i++ )
    {
        if( ( code >> i ) & 1 )
        {
            intervals.push_back( 1149 * US ); // ONE: duty 75%
            intervals.push_back( 382 * US );
        }
        else
        {
            intervals.push_back( 382 * US ); // ZERO: duty 25%
            intervals.push_back( 1149 * US );
        }
    }
}

// configures the input channel and (optionally) the analyzer's bit order
Channel ConfigureAnalyzer( Instance& plugin, U32 byte_order )
{
    Channel chan( 0, 0, DIGITAL_CHANNEL );

    AnalyzerSettings* settings = plugin.GetSettings();
    MockSettings* mock = MockSettings::MockFromSettings( settings );

    mock->GetSetting( "RF" )->mChannel = chan;
    mock->GetSetting( "Bit order" )->SetNumberedListIndexByValue( byte_order );

    settings->SetSettingsFromInterfaces();
    return chan;
}

// counts markers by type
U32 CountMarkers( MockResultData* results, AnalyzerResults::MarkerType type )
{
    U32 count = 0;
    for( U32 i = 0; i < results->TotalMarkerCount(); i++ )
    {
        if( results->GetMarker( i ).type == type )
            count++;
    }
    return count;
}

void testDecodeLibraryOrder()
{
    Instance plugin( ANALYZER_NAME );
    plugin.SetSampleRate( SAMPLE_RATE );

    Channel chan = ConfigureAnalyzer( plugin, BYTE_ORDER_LIBRARY );

    MockChannelData channelData( &plugin );
    channelData.TestSetInitialBitState( BIT_LOW );

    std::vector<double> intervals;
    intervals.push_back( 20000 * US ); // initial silence
    for( int t = 0; t < 3; t++ )
        AppendFrame( intervals, CODE );
    intervals.push_back( 382 * US ); // final pulse to close the last bit

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    // 3 frames: each is 1 sync + 3 bytes
    TEST_VERIFY_EQ( results->TotalFrameCount(), 12 );

    const U64 expected_bytes[ 3 ] = { 0x12, 0x34, 0x56 };

    for( U64 frame = 0; frame < 3; frame++ )
    {
        const Frame& sync = results->GetFrame( frame * 4 );
        TEST_VERIFY_EQ( sync.mType, RF_SYNC );
        // sync period: 382 + 11904 = 12286 us (with tolerance for sample rounding)
        TEST_VERIFY( sync.mData1 > 12280 && sync.mData1 < 12292 );

        for( U64 b = 0; b < 3; b++ )
        {
            const Frame& byte_frame = results->GetFrame( frame * 4 + 1 + b );
            TEST_VERIFY_EQ( byte_frame.mType, RF_BYTE );
            TEST_VERIFY_EQ( byte_frame.mData2, b );
            TEST_VERIFY_EQ( byte_frame.mData1, expected_bytes[ b ] );
        }
    }

    // markers: per frame 1 Start + 24 bits. 0x563412 has 9 ones and 15 zeros
    TEST_VERIFY_EQ( CountMarkers( results, AnalyzerResults::Start ), 3 );
    TEST_VERIFY_EQ( CountMarkers( results, AnalyzerResults::One ), 27 );
    TEST_VERIFY_EQ( CountMarkers( results, AnalyzerResults::Zero ), 45 );

    // one complete frame = one packet
    TEST_VERIFY_EQ( results->TotalPacketCount(), 3 );

    // bubble text of the first byte (frame 1): "Lo: 0x12 [00010010]"
    plugin.GenerateBubbleText( 1, chan, Hexadecimal );
    TEST_VERIFY( results->TotalStringCount() >= 3 );
    TEST_VERIFY_EQ_CHARS( results->GetString( results->TotalStringCount() - 1 ).c_str(), "Lo: 0x12 [00010010]" );

    std::cout << "testDecodeLibraryOrder ok" << std::endl;
}

void testDecodeMsbFirstOrder()
{
    Instance plugin( ANALYZER_NAME );
    plugin.SetSampleRate( SAMPLE_RATE );

    Channel chan = ConfigureAnalyzer( plugin, BYTE_ORDER_MSB_FIRST );

    MockChannelData channelData( &plugin );
    channelData.TestSetInitialBitState( BIT_LOW );

    std::vector<double> intervals;
    intervals.push_back( 20000 * US );
    AppendFrame( intervals, CODE );
    intervals.push_back( 382 * US );

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    TEST_VERIFY_EQ( results->TotalFrameCount(), 4 );

    // with the first bit as MSB the bytes come out bit-reversed:
    // 0x12 -> 0x48, 0x34 -> 0x2C, 0x56 -> 0x6A
    const U64 expected_bytes[ 3 ] = { 0x48, 0x2C, 0x6A };
    for( U64 b = 0; b < 3; b++ )
    {
        const Frame& byte_frame = results->GetFrame( 1 + b );
        TEST_VERIFY_EQ( byte_frame.mType, RF_BYTE );
        TEST_VERIFY_EQ( byte_frame.mData1, expected_bytes[ b ] );
    }

    std::cout << "testDecodeMsbFirstOrder ok" << std::endl;
}

void testTrailingOneBeforePause()
{
    // The last bit of the last frame of a burst gets its low part stretched by
    // the pause between bursts. If that bit is a ONE, its duty falls inside the
    // sync window and must not be mistaken for a SYNC.
    const U32 CODE_HI1 = 0xD63412; // bit 23 = 1 (Lo=0x12, Mi=0x34, Hi=0xD6)

    Instance plugin( ANALYZER_NAME );
    plugin.SetSampleRate( SAMPLE_RATE );

    Channel chan = ConfigureAnalyzer( plugin, BYTE_ORDER_LIBRARY );

    MockChannelData channelData( &plugin );
    channelData.TestSetInitialBitState( BIT_LOW );

    std::vector<double> intervals;
    intervals.push_back( 20000 * US );

    AppendFrame( intervals, CODE_HI1 );
    intervals.back() += 60000 * US; // pause between bursts: stretches the last bit's low part

    AppendFrame( intervals, CODE ); // second burst
    intervals.push_back( 382 * US ); // final pulse to close the last bit

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    // both complete frames: 2 x (1 sync + 3 bytes), no false syncs
    TEST_VERIFY_EQ( results->TotalFrameCount(), 8 );
    TEST_VERIFY_EQ( results->TotalPacketCount(), 2 );

    const U64 expected_1[ 3 ] = { 0x12, 0x34, 0xD6 };
    const U64 expected_2[ 3 ] = { 0x12, 0x34, 0x56 };
    for( U64 b = 0; b < 3; b++ )
    {
        const Frame& byte_1 = results->GetFrame( 1 + b );
        TEST_VERIFY_EQ( byte_1.mType, RF_BYTE );
        TEST_VERIFY_EQ( byte_1.mData1, expected_1[ b ] );

        const Frame& byte_2 = results->GetFrame( 5 + b );
        TEST_VERIFY_EQ( byte_2.mType, RF_BYTE );
        TEST_VERIFY_EQ( byte_2.mData1, expected_2[ b ] );
    }

    std::cout << "testTrailingOneBeforePause ok" << std::endl;
}

void testNoiseDiscardsFrame()
{
    Instance plugin( ANALYZER_NAME );
    plugin.SetSampleRate( SAMPLE_RATE );

    Channel chan = ConfigureAnalyzer( plugin, BYTE_ORDER_LIBRARY );

    MockChannelData channelData( &plugin );
    channelData.TestSetInitialBitState( BIT_LOW );

    std::vector<double> intervals;
    intervals.push_back( 20000 * US );

    AppendFrame( intervals, CODE ); // frame 1: complete

    // frame 2: sync + 4 bits + noise glitch (period 230us < min pulse)
    intervals.push_back( 382 * US );
    intervals.push_back( 11904 * US );
    for( int i = 0; i < 4; i++ )
    {
        intervals.push_back( 382 * US );
        intervals.push_back( 1149 * US );
    }
    intervals.push_back( 30 * US ); // glitch
    intervals.push_back( 200 * US );
    for( int i = 0; i < 20; i++ ) // the rest of the frame must be ignored
    {
        intervals.push_back( 382 * US );
        intervals.push_back( 1149 * US );
    }

    AppendFrame( intervals, CODE ); // frame 3: complete

    intervals.push_back( 382 * US );

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    // frames 1 and 3 complete (4 frames each), frame 2 only the sync
    TEST_VERIFY_EQ( results->TotalFrameCount(), 9 );
    TEST_VERIFY_EQ( results->TotalPacketCount(), 2 );

    // the decoded bytes are still correct
    U32 bytes_seen = 0;
    for( U64 i = 0; i < results->TotalFrameCount(); i++ )
    {
        const Frame& f = results->GetFrame( i );
        if( f.mType == RF_BYTE )
        {
            const U64 expected[ 3 ] = { 0x12, 0x34, 0x56 };
            TEST_VERIFY_EQ( f.mData1, expected[ f.mData2 ] );
            bytes_seen++;
        }
    }
    TEST_VERIFY_EQ( bytes_seen, 6 );

    std::cout << "testNoiseDiscardsFrame ok" << std::endl;
}

} // namespace

int main( int argc, char* argv[] )
{
    testDecodeLibraryOrder();
    testDecodeMsbFirstOrder();
    testTrailingOneBeforePause();
    testNoiseDiscardsFrame();

    std::cout << "all tests ok" << std::endl;
    return EXIT_SUCCESS;
}
