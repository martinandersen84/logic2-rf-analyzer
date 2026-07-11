/*
 * Genera una señal RF simulada para probar el analizador sin hardware
 * (en Logic 2 usando el modo demo).
 *
 * Emite rafagas de 4 tramas [SYNC + 24 bits] con el codigo:
 *   Lo = 0x12, Mi = 0x34, Hi = 0x56  (convencion rf_library, primer bit = LSB)
 * y una pausa entre rafagas, como haria un mando a distancia real.
 *
 * Tiempos tomados de rf_tx.c de la libreria rf_library:
 *   pulso corto = 382 uS, pulso largo = 1149 uS, sync low = 11904 uS
 */

#include "RFSimulationDataGenerator.h"
#include "RFAnalyzerSettings.h"
#include <AnalyzerHelpers.h>

// tiempos en uS (de rf_tx.c)
#define T_CORTO 382
#define T_LARGO 1149
#define T_SYNC_LOW 11904
#define T_PAUSA_RAFAGA 60000 // pausa entre rafagas de tramas

#define CODIGO_SIMULADO 0x563412 // bit i de este valor = bit i recibido (Lo=0x12, Mi=0x34, Hi=0x56)
#define TRAMAS_POR_RAFAGA 4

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

    // un poco de silencio inicial
    mRFSimulationData.Advance( UsToSamples( 20000 ) );
}

U32 RFSimulationDataGenerator::UsToSamples( U32 us )
{
    return ( U32 )( ( ( U64 )us * mSimulationSampleRateHz ) / 1000000 );
}

void RFSimulationDataGenerator::SendPulse( U32 high_us, U32 low_us )
{
    // la señal esta en LOW; genera la parte alta y luego la baja
    mRFSimulationData.Transition(); // LOW -> HIGH
    mRFSimulationData.Advance( UsToSamples( high_us ) );
    mRFSimulationData.Transition(); // HIGH -> LOW
    mRFSimulationData.Advance( UsToSamples( low_us ) );
}

void RFSimulationDataGenerator::CreateBurst()
{
    for( U32 trama = 0; trama < TRAMAS_POR_RAFAGA; trama++ )
    {
        // SYNC al principio de cada trama (como los mandos learning code)
        SendPulse( T_CORTO, T_SYNC_LOW );

        // 24 bits de datos
        for( U32 i = 0; i < 24; i++ )
        {
            if( ( CODIGO_SIMULADO >> i ) & 1 )
                SendPulse( T_LARGO, T_CORTO ); // UNO: duty 75%
            else
                SendPulse( T_CORTO, T_LARGO ); // CERO: duty 25%
        }
    }

    // pausa entre rafagas
    mRFSimulationData.Advance( UsToSamples( T_PAUSA_RAFAGA ) );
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
