/* =============================================================================
 * Analizador RF para Saleae Logic 2
 *
 * Decodifica tramas de 24 bits + 1 sync generadas por encoders tipo
 * EV1527 / PT2260 / PT2262 / PT2240B, siguiendo las mismas reglas que la
 * libreria rf_library de IDEAA Lab (version de decodificacion V2):
 *
 *   - Cada bit es un pulso (parte alta + parte baja):
 *       CERO: duty ~25%  (duty < periodo/2)
 *       UNO:  duty ~75%  (duty >= periodo/2)
 *       SYNC: duty ~3.1% (periodo/64 < duty < periodo/16, periodo >= 8 pulsos)
 *   - Pulsos con periodo menor a "Pulso minimo" se descartan como ruido.
 *   - El SYNC marca el inicio de la trama; los siguientes 24 bits la componen.
 *
 * Autor: Martin Andersen - IDEAA Lab
 * ========================================================================== */

#include "RFAnalyzer.h"
#include "RFAnalyzerSettings.h"
#include <AnalyzerChannelData.h>

RFAnalyzer::RFAnalyzer() : Analyzer2(), mSettings( new RFAnalyzerSettings() ), mSimulationInitilized( false )
{
    SetAnalyzerSettings( mSettings.get() );
    UseFrameV2();
}

RFAnalyzer::~RFAnalyzer()
{
    KillThread();
}

void RFAnalyzer::SetupResults()
{
    mResults.reset( new RFAnalyzerResults( this, mSettings.get() ) );
    SetAnalyzerResults( mResults.get() );
    mResults->AddChannelBubblesWillAppearOn( mSettings->mInputChannel );
}

// convierte una pareja de bits (en orden de recepcion) a su simbolo trinario
// segun la convencion PT2262: 00 = '0', 11 = '1', 01 = 'F' (pin flotando)
static char ParTrinario( U8 primero, U8 segundo )
{
    if( primero == 0 && segundo == 0 )
        return '0';
    if( primero == 1 && segundo == 1 )
        return '1';
    if( primero == 0 && segundo == 1 )
        return 'F';
    return '?';
}

void RFAnalyzer::WorkerThread()
{
    mSampleRateHz = GetSampleRate();
    mRF = GetAnalyzerChannelData( mSettings->mInputChannel );

    double samples_per_us = ( double )mSampleRateHz / 1000000.0;

    U64 min_pulse_samples = ( U64 )( mSettings->mMinPulseUs * samples_per_us );
    U64 min_sync_samples = min_pulse_samples * 8; // un sync dura al menos 8 periodos de pulso

    // estado de la decodificacion
    bool sincronizado = false;  // se recibio un SYNC valido y estamos juntando bits
    U32 bit_count = 0;          // bits recibidos desde el ultimo SYNC
    U8 bits[ 24 ];              // bits crudos en orden de recepcion
    U8 bytes_trama[ 3 ];        // bytes ya convertidos segun el orden elegido
    U64 inicio_byte = 0;        // muestra donde empieza el byte en curso
    U64 inicio_trama = 0;       // muestra donde empieza el primer bit de la trama

    // arrancamos en un flanco ascendente
    if( mRF->GetBitState() == BIT_HIGH )
        mRF->AdvanceToNextEdge(); // ahora esta en un flanco descendente
    mRF->AdvanceToNextEdge();     // flanco ascendente

    U64 subida = mRF->GetSampleNumber();

    for( ;; )
    {
        CheckIfThreadShouldExit();

        mRF->AdvanceToNextEdge(); // flanco descendente (fin de la parte alta)
        U64 bajada = mRF->GetSampleNumber();

        mRF->AdvanceToNextEdge(); // flanco ascendente (fin del periodo)
        U64 proxima_subida = mRF->GetSampleNumber();

        U64 periodo = proxima_subida - subida; // duracion total del pulso, en muestras
        U64 duty = bajada - subida;            // duracion de la parte alta, en muestras

        if( periodo < min_pulse_samples )
        {
            // ruido: pulso demasiado corto, se descarta la trama en curso
            sincronizado = false;
            ReportProgress( proxima_subida );
            subida = proxima_subida;
            continue;
        }

        U64 sync_min = periodo >> 6; // duty del sync tiene que superar periodo/64
        U64 sync_max = periodo >> 4; // duty del sync tiene que ser menor a periodo/16
        U64 mitad = periodo >> 1;    // umbral entre CERO y UNO

        U64 centro_alta = ( subida + bajada ) / 2; // posicion para los markers

        if( duty > sync_min && duty < sync_max && periodo >= min_sync_samples )
        {
            /* PULSO SYNC: arranca una trama nueva */
            mResults->AddMarker( centro_alta, AnalyzerResults::Start, mSettings->mInputChannel );

            Frame frame;
            frame.mType = ( U8 )RF_SYNC;
            frame.mFlags = 0;
            frame.mData1 = ( U64 )( periodo / samples_per_us ); // periodo en uS
            frame.mData2 = 0;
            frame.mStartingSampleInclusive = subida;
            frame.mEndingSampleInclusive = proxima_subida - 1;
            mResults->AddFrame( frame );

            FrameV2 frame_v2;
            frame_v2.AddInteger( "periodo_us", ( S64 )( periodo / samples_per_us ) );
            mResults->AddFrameV2( frame_v2, "sync", subida, proxima_subida - 1 );

            mResults->CommitResults();

            sincronizado = true;
            bit_count = 0;
        }
        else if( sincronizado )
        {
            /* PULSO DE DATO: cero o uno segun el duty */
            U8 bit = ( duty >= mitad ) ? 1 : 0;

            mResults->AddMarker( centro_alta, bit ? AnalyzerResults::One : AnalyzerResults::Zero, mSettings->mInputChannel );

            bits[ bit_count ] = bit;

            if( ( bit_count % 8 ) == 0 )
                inicio_byte = subida;
            if( bit_count == 0 )
                inicio_trama = subida;

            if( mSettings->mBitsEnTabla )
            {
                FrameV2 frame_v2;
                frame_v2.AddInteger( "bit", bit_count );
                frame_v2.AddInteger( "valor", bit );
                mResults->AddFrameV2( frame_v2, "bit", subida, proxima_subida - 1 );
            }

            bit_count++;

            if( ( bit_count % 8 ) == 0 )
            {
                /* BYTE COMPLETO */
                U32 indice = ( bit_count / 8 ) - 1; // 0=Lo, 1=Mi, 2=Hi
                const U8* bits_byte = &bits[ indice * 8 ];

                U8 valor = 0;
                for( U32 j = 0; j < 8; j++ )
                {
                    if( mSettings->mByteOrder == BYTE_ORDER_LIBRARY )
                        valor |= bits_byte[ j ] << j; // primer bit recibido = LSB (rf_library)
                    else
                        valor = ( valor << 1 ) | bits_byte[ j ]; // primer bit recibido = MSB
                }
                bytes_trama[ indice ] = valor;

                Frame frame;
                frame.mType = ( U8 )RF_BYTE;
                frame.mFlags = 0;
                frame.mData1 = valor;
                frame.mData2 = indice;
                frame.mStartingSampleInclusive = inicio_byte;
                frame.mEndingSampleInclusive = proxima_subida - 1;
                mResults->AddFrame( frame );

                FrameV2 frame_v2;
                frame_v2.AddString( "byte", RFAnalyzerResults::ByteName( indice ) );
                frame_v2.AddByte( "valor", valor );
                mResults->AddFrameV2( frame_v2, "byte", inicio_byte, proxima_subida - 1 );

                if( bit_count == 24 )
                {
                    /* TRAMA COMPLETA */
                    char trinario[ 13 ];
                    for( U32 p = 0; p < 12; p++ )
                        trinario[ p ] = ParTrinario( bits[ p * 2 ], bits[ p * 2 + 1 ] );
                    trinario[ 12 ] = 0;

                    U64 addr = ( ( U64 )bytes_trama[ 1 ] << 8 ) | bytes_trama[ 0 ];

                    FrameV2 trama_v2;
                    trama_v2.AddByte( "lo", bytes_trama[ 0 ] );
                    trama_v2.AddByte( "mi", bytes_trama[ 1 ] );
                    trama_v2.AddByte( "hi", bytes_trama[ 2 ] );
                    trama_v2.AddInteger( "addr", ( S64 )addr );
                    trama_v2.AddByte( "dat", bytes_trama[ 2 ] );
                    trama_v2.AddString( "trinario", trinario );
                    mResults->AddFrameV2( trama_v2, "trama", inicio_trama, proxima_subida - 1 );

                    mResults->CommitPacketAndStartNewPacket();

                    sincronizado = false; // esperamos el proximo SYNC
                }

                mResults->CommitResults();
            }
        }
        // si no hay sync previo, el pulso se ignora (igual que rf_library V2)

        ReportProgress( proxima_subida );
        subida = proxima_subida;
    }
}

bool RFAnalyzer::NeedsRerun()
{
    return false;
}

U32 RFAnalyzer::GenerateSimulationData( U64 minimum_sample_index, U32 device_sample_rate,
                                        SimulationChannelDescriptor** simulation_channels )
{
    if( mSimulationInitilized == false )
    {
        mSimulationDataGenerator.Initialize( GetSimulationSampleRate(), mSettings.get() );
        mSimulationInitilized = true;
    }

    return mSimulationDataGenerator.GenerateSimulationData( minimum_sample_index, device_sample_rate, simulation_channels );
}

U32 RFAnalyzer::GetMinimumSampleRateHz()
{
    return 25000;
}

const char* RFAnalyzer::GetAnalyzerName() const
{
    return "RF 24 bits + Sync (EV1527/PT2260)";
}

const char* GetAnalyzerName()
{
    return "RF 24 bits + Sync (EV1527/PT2260)";
}

Analyzer* CreateAnalyzer()
{
    return new RFAnalyzer();
}

void DestroyAnalyzer( Analyzer* analyzer )
{
    delete analyzer;
}
