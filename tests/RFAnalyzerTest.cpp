/*
 * Tests del analizador RF usando el test harness del AnalyzerSDK.
 *
 * Genera una señal simulada con los tiempos reales de rf_tx.c
 * (pulso corto 382uS, largo 1149uS, sync low 11904uS) y verifica que el
 * analizador decodifique los mismos bytes que decodificaria rf_library.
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

const U32 CODIGO = 0x563412; // Lo=0x12, Mi=0x34, Hi=0x56 (convencion rf_library)

const char* ANALYZER_NAME = "RF 24 bits + Sync (EV1527/PT2260)";

// agrega una trama completa (sync + 24 bits) a la lista de intervalos.
// los intervalos alternan de estado empezando por la parte alta del sync.
void AppendTrama( std::vector<double>& intervals, U32 codigo )
{
    // SYNC
    intervals.push_back( 382 * US );
    intervals.push_back( 11904 * US );

    // 24 bits, el bit i del codigo es el bit i recibido
    for( int i = 0; i < 24; i++ )
    {
        if( ( codigo >> i ) & 1 )
        {
            intervals.push_back( 1149 * US ); // UNO: duty 75%
            intervals.push_back( 382 * US );
        }
        else
        {
            intervals.push_back( 382 * US ); // CERO: duty 25%
            intervals.push_back( 1149 * US );
        }
    }
}

// configura el canal de entrada y (opcional) el orden de bits del analizador
Channel ConfigureAnalyzer( Instance& plugin, U32 byte_order )
{
    Channel chan( 0, 0, DIGITAL_CHANNEL );

    AnalyzerSettings* settings = plugin.GetSettings();
    MockSettings* mock = MockSettings::MockFromSettings( settings );

    mock->GetSetting( "RF" )->mChannel = chan;
    mock->GetSetting( "Orden de bits" )->SetNumberedListIndexByValue( byte_order );

    settings->SetSettingsFromInterfaces();
    return chan;
}

// cuenta markers por tipo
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
    intervals.push_back( 20000 * US ); // silencio inicial
    for( int t = 0; t < 3; t++ )
        AppendTrama( intervals, CODIGO );
    intervals.push_back( 382 * US ); // pulso final para cerrar el ultimo bit

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    // 3 tramas: cada una es 1 sync + 3 bytes
    TEST_VERIFY_EQ( results->TotalFrameCount(), 12 );

    const U64 bytes_esperados[ 3 ] = { 0x12, 0x34, 0x56 };

    for( U64 trama = 0; trama < 3; trama++ )
    {
        const Frame& sync = results->GetFrame( trama * 4 );
        TEST_VERIFY_EQ( sync.mType, RF_SYNC );
        // periodo del sync: 382 + 11904 = 12286 uS (con tolerancia por redondeo de muestras)
        TEST_VERIFY( sync.mData1 > 12280 && sync.mData1 < 12292 );

        for( U64 b = 0; b < 3; b++ )
        {
            const Frame& byte_frame = results->GetFrame( trama * 4 + 1 + b );
            TEST_VERIFY_EQ( byte_frame.mType, RF_BYTE );
            TEST_VERIFY_EQ( byte_frame.mData2, b );
            TEST_VERIFY_EQ( byte_frame.mData1, bytes_esperados[ b ] );
        }
    }

    // markers: por trama 1 Start + 24 bits. 0x563412 tiene 9 unos y 15 ceros
    TEST_VERIFY_EQ( CountMarkers( results, AnalyzerResults::Start ), 3 );
    TEST_VERIFY_EQ( CountMarkers( results, AnalyzerResults::One ), 27 );
    TEST_VERIFY_EQ( CountMarkers( results, AnalyzerResults::Zero ), 45 );

    // una trama completa = un packet
    TEST_VERIFY_EQ( results->TotalPacketCount(), 3 );

    // texto de burbuja del primer byte (frame 1): "Lo: 0x12 [00010010]"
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
    AppendTrama( intervals, CODIGO );
    intervals.push_back( 382 * US );

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    TEST_VERIFY_EQ( results->TotalFrameCount(), 4 );

    // con el primer bit como MSB los bytes quedan con los bits invertidos:
    // 0x12 -> 0x48, 0x34 -> 0x2C, 0x56 -> 0x6A
    const U64 bytes_esperados[ 3 ] = { 0x48, 0x2C, 0x6A };
    for( U64 b = 0; b < 3; b++ )
    {
        const Frame& byte_frame = results->GetFrame( 1 + b );
        TEST_VERIFY_EQ( byte_frame.mType, RF_BYTE );
        TEST_VERIFY_EQ( byte_frame.mData1, bytes_esperados[ b ] );
    }

    std::cout << "testDecodeMsbFirstOrder ok" << std::endl;
}

void testUltimoBitUnoAntesDePausa()
{
    // El ultimo bit de la ultima trama de una rafaga queda con la parte baja
    // estirada por la pausa entre rafagas. Si ese bit es un UNO, el duty queda
    // dentro de la ventana de sync y no debe confundirse con un SYNC.
    const U32 CODIGO_HI1 = 0xD63412; // bit 23 = 1 (Lo=0x12, Mi=0x34, Hi=0xD6)

    Instance plugin( ANALYZER_NAME );
    plugin.SetSampleRate( SAMPLE_RATE );

    Channel chan = ConfigureAnalyzer( plugin, BYTE_ORDER_LIBRARY );

    MockChannelData channelData( &plugin );
    channelData.TestSetInitialBitState( BIT_LOW );

    std::vector<double> intervals;
    intervals.push_back( 20000 * US );

    AppendTrama( intervals, CODIGO_HI1 );
    intervals.back() += 60000 * US; // pausa entre rafagas: estira el low del ultimo bit

    AppendTrama( intervals, CODIGO ); // segunda rafaga
    intervals.push_back( 382 * US ); // pulso final para cerrar el ultimo bit

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    // las dos tramas completas: 2 x (1 sync + 3 bytes), sin syncs falsos
    TEST_VERIFY_EQ( results->TotalFrameCount(), 8 );
    TEST_VERIFY_EQ( results->TotalPacketCount(), 2 );

    const U64 esperados_1[ 3 ] = { 0x12, 0x34, 0xD6 };
    const U64 esperados_2[ 3 ] = { 0x12, 0x34, 0x56 };
    for( U64 b = 0; b < 3; b++ )
    {
        const Frame& byte_1 = results->GetFrame( 1 + b );
        TEST_VERIFY_EQ( byte_1.mType, RF_BYTE );
        TEST_VERIFY_EQ( byte_1.mData1, esperados_1[ b ] );

        const Frame& byte_2 = results->GetFrame( 5 + b );
        TEST_VERIFY_EQ( byte_2.mType, RF_BYTE );
        TEST_VERIFY_EQ( byte_2.mData1, esperados_2[ b ] );
    }

    std::cout << "testUltimoBitUnoAntesDePausa ok" << std::endl;
}

void testRuidoDescartaTrama()
{
    Instance plugin( ANALYZER_NAME );
    plugin.SetSampleRate( SAMPLE_RATE );

    Channel chan = ConfigureAnalyzer( plugin, BYTE_ORDER_LIBRARY );

    MockChannelData channelData( &plugin );
    channelData.TestSetInitialBitState( BIT_LOW );

    std::vector<double> intervals;
    intervals.push_back( 20000 * US );

    AppendTrama( intervals, CODIGO ); // trama 1: completa

    // trama 2: sync + 4 bits + glitch de ruido (periodo 230uS < pulso minimo)
    intervals.push_back( 382 * US );
    intervals.push_back( 11904 * US );
    for( int i = 0; i < 4; i++ )
    {
        intervals.push_back( 382 * US );
        intervals.push_back( 1149 * US );
    }
    intervals.push_back( 30 * US ); // glitch
    intervals.push_back( 200 * US );
    for( int i = 0; i < 20; i++ ) // el resto de la trama debe ignorarse
    {
        intervals.push_back( 382 * US );
        intervals.push_back( 1149 * US );
    }

    AppendTrama( intervals, CODIGO ); // trama 3: completa

    intervals.push_back( 382 * US );

    channelData.TestAppendIntervals( SAMPLE_RATE, 0.0, intervals );
    channelData.ResetCurrentSample();
    plugin.SetChannelData( chan, &channelData );

    TEST_VERIFY_EQ( plugin.RunAnalyzerWorker(), Instance::WorkerRanOutOfData );

    MockResultData* results = MockResultData::MockFromResults( plugin.GetResults() );

    // tramas 1 y 3 completas (4 frames c/u), trama 2 solo el sync
    TEST_VERIFY_EQ( results->TotalFrameCount(), 9 );
    TEST_VERIFY_EQ( results->TotalPacketCount(), 2 );

    // los bytes decodificados siguen siendo los correctos
    U32 bytes_vistos = 0;
    for( U64 i = 0; i < results->TotalFrameCount(); i++ )
    {
        const Frame& f = results->GetFrame( i );
        if( f.mType == RF_BYTE )
        {
            const U64 esperados[ 3 ] = { 0x12, 0x34, 0x56 };
            TEST_VERIFY_EQ( f.mData1, esperados[ f.mData2 ] );
            bytes_vistos++;
        }
    }
    TEST_VERIFY_EQ( bytes_vistos, 6 );

    std::cout << "testRuidoDescartaTrama ok" << std::endl;
}

} // namespace

int main( int argc, char* argv[] )
{
    testDecodeLibraryOrder();
    testDecodeMsbFirstOrder();
    testUltimoBitUnoAntesDePausa();
    testRuidoDescartaTrama();

    std::cout << "todos los tests ok" << std::endl;
    return EXIT_SUCCESS;
}
