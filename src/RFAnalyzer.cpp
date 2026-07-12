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
    U64 suma_periodos = 0;      // suma de los periodos de los bits de la trama en curso
    U8 bits[ 24 ];              // bits crudos en orden de recepcion
    U8 bytes_trama[ 3 ];        // bytes ya convertidos segun el orden elegido
    U64 inicio_byte = 0;        // muestra donde empieza el byte en curso
    U64 inicio_trama = 0;       // muestra donde empieza el primer bit de la trama

    // agrega una fila en la tabla avisando que una trama empezada se descarto
    // sin completar los 24 bits, para que se vea el motivo en la captura
    auto marcar_incompleta = [ & ]( U64 hasta, const char* motivo ) {
        FrameV2 frame_v2;
        frame_v2.AddInteger( "bits_recibidos", ( S64 )bit_count );
        frame_v2.AddString( "motivo", motivo );
        mResults->AddFrameV2( frame_v2, "incompleta", inicio_trama, hasta );
    };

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
            if( sincronizado && bit_count > 0 )
                marcar_incompleta( subida - 1, "ruido" );
            sincronizado = false;
            ReportProgress( proxima_subida );
            subida = proxima_subida;
            continue;
        }

        U64 sync_min = periodo >> 6; // duty del sync tiene que superar periodo/64
        U64 sync_max = periodo >> 4; // duty del sync tiene que ser menor a periodo/16

        U64 centro_alta = ( subida + bajada ) / 2; // posicion para los markers

        // periodo tipico de los bits de la trama en curso, para reconocer pulsos
        // con la parte baja estirada por la pausa entre rafagas
        U64 periodo_tipico = ( sincronizado && bit_count > 0 ) ? ( suma_periodos / bit_count ) : 0;

        bool es_sync = ( duty > sync_min && duty < sync_max && periodo >= min_sync_samples );

        // el ultimo bit de una rafaga queda con la parte baja estirada por la pausa:
        // un UNO asi tiene el duty chico frente al periodo y parece un sync, pero su
        // parte alta es larga comparada con la de los bits ya recibidos (la parte
        // alta de un sync real es un pulso corto)
        if( es_sync && periodo_tipico != 0 && duty * 2 >= periodo_tipico )
            es_sync = false;

        if( es_sync )
        {
            /* PULSO SYNC: arranca una trama nueva */
            if( sincronizado && bit_count > 0 )
                marcar_incompleta( subida - 1, "sync inesperado" );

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
            suma_periodos = 0;
        }
        else if( sincronizado )
        {
            /* PULSO DE DATO: cero o uno segun el duty */

            // si la parte baja quedo estirada por la pausa entre rafagas, el bit
            // se clasifica y se dibuja usando el periodo tipico de la trama
            U64 periodo_bit = periodo;
            if( periodo_tipico != 0 && periodo > periodo_tipico * 4 )
                periodo_bit = periodo_tipico;
            U64 fin_pulso = subida + periodo_bit - 1;

            U8 bit = ( duty >= periodo_bit / 2 ) ? 1 : 0;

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
                mResults->AddFrameV2( frame_v2, "bit", subida, fin_pulso );
            }

            bit_count++;
            suma_periodos += periodo_bit;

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
                frame.mEndingSampleInclusive = fin_pulso;
                mResults->AddFrame( frame );

                FrameV2 frame_v2;
                frame_v2.AddString( "byte", RFAnalyzerResults::ByteName( indice ) );
                frame_v2.AddByte( "valor", valor );
                mResults->AddFrameV2( frame_v2, "byte", inicio_byte, fin_pulso );

                if( bit_count == 24 )
                {
                    /* TRAMA COMPLETA */
                    char trinario[ 13 ];
                    for( U32 p = 0; p < 12; p++ )
                        trinario[ p ] = RFAnalyzerResults::ParTrinario( bits[ p * 2 ], bits[ p * 2 + 1 ] );
                    trinario[ 12 ] = 0;

                    U64 addr = ( ( U64 )bytes_trama[ 1 ] << 8 ) | bytes_trama[ 0 ];

                    FrameV2 trama_v2;
                    trama_v2.AddByte( "lo", bytes_trama[ 0 ] );
                    trama_v2.AddByte( "mi", bytes_trama[ 1 ] );
                    trama_v2.AddByte( "hi", bytes_trama[ 2 ] );
                    trama_v2.AddInteger( "addr", ( S64 )addr );
                    trama_v2.AddByte( "dat", bytes_trama[ 2 ] );
                    trama_v2.AddString( "trinario", trinario );
                    mResults->AddFrameV2( trama_v2, "trama", inicio_trama, fin_pulso );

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
