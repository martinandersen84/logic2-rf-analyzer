#include "RFAnalyzerResults.h"
#include <AnalyzerHelpers.h>
#include "RFAnalyzer.h"
#include "RFAnalyzerSettings.h"
#include <iostream>
#include <fstream>
#include <cstdio>
#include <cstring>

RFAnalyzerResults::RFAnalyzerResults( RFAnalyzer* analyzer, RFAnalyzerSettings* settings )
    : AnalyzerResults(), mSettings( settings ), mAnalyzer( analyzer )
{
}

RFAnalyzerResults::~RFAnalyzerResults()
{
}

const char* RFAnalyzerResults::ByteName( U64 index )
{
    switch( index )
    {
    case 0:
        return "Lo";
    case 1:
        return "Mi";
    case 2:
        return "Hi";
    default:
        return "?";
    }
}

char RFAnalyzerResults::ParTrinario( U8 primero, U8 segundo )
{
    if( primero == 0 && segundo == 0 )
        return '0';
    if( primero == 1 && segundo == 1 )
        return '1';
    if( primero == 0 && segundo == 1 )
        return 'F';
    return '?';
}

void RFAnalyzerResults::TrinarioDeBytes( const U8 bytes[ 3 ], U32 byte_order, char* result )
{
    U8 bits[ 24 ];
    for( U32 b = 0; b < 3; b++ )
    {
        for( U32 j = 0; j < 8; j++ )
        {
            if( byte_order == BYTE_ORDER_LIBRARY )
                bits[ b * 8 + j ] = ( bytes[ b ] >> j ) & 1; // bit j del byte = bit j recibido
            else
                bits[ b * 8 + j ] = ( bytes[ b ] >> ( 7 - j ) ) & 1; // primer bit recibido = MSB
        }
    }

    for( U32 p = 0; p < 12; p++ )
        result[ p ] = ParTrinario( bits[ p * 2 ], bits[ p * 2 + 1 ] );
    result[ 12 ] = 0;
}

void RFAnalyzerResults::ByteToBinaryString( U8 value, char* result, U32 result_max_length )
{
    if( result_max_length < 9 )
    {
        if( result_max_length > 0 )
            result[ 0 ] = 0;
        return;
    }

    for( U32 i = 0; i < 8; i++ )
        result[ i ] = ( ( value >> ( 7 - i ) ) & 1 ) ? '1' : '0';
    result[ 8 ] = 0;
}

void RFAnalyzerResults::GenerateBubbleText( U64 frame_index, Channel& channel, DisplayBase display_base )
{
    ClearResultStrings();
    Frame frame = GetFrame( frame_index );

    if( frame.mType == RF_SYNC )
    {
        char periodo[ 32 ];
        snprintf( periodo, sizeof( periodo ), "SYNC (%llu uS)", ( unsigned long long )frame.mData1 );

        AddResultString( "S" );
        AddResultString( "SYNC" );
        AddResultString( periodo );
    }
    else // RF_BYTE
    {
        char numero[ 64 ];
        AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, numero, sizeof( numero ) );

        char binario[ 9 ];
        ByteToBinaryString( ( U8 )frame.mData1, binario, sizeof( binario ) );

        const char* nombre = ByteName( frame.mData2 );

        char corto[ 80 ];
        char largo[ 96 ];
        snprintf( corto, sizeof( corto ), "%s: %s", nombre, numero );
        snprintf( largo, sizeof( largo ), "%s: %s [%s]", nombre, numero, binario );

        AddResultString( numero );
        AddResultString( corto );
        AddResultString( largo );
    }
}

void RFAnalyzerResults::GenerateExportFile( const char* file, DisplayBase display_base, U32 export_type_user_id )
{
    std::ofstream file_stream( file, std::ios::out );

    U64 trigger_sample = mAnalyzer->GetTriggerSample();
    U32 sample_rate = mAnalyzer->GetSampleRate();

    file_stream << "Tiempo [s],Lo,Mi,Hi,Addr,Dat,Trinario" << std::endl;

    U64 num_frames = GetNumFrames();

    // los bytes llegan en orden Lo, Mi, Hi; al completar Hi se exporta la trama entera
    bool tiene_lo = false, tiene_mi = false;
    U64 valor_lo = 0, valor_mi = 0;
    U64 muestra_inicio_trama = 0;

    for( U64 i = 0; i < num_frames; i++ )
    {
        Frame frame = GetFrame( i );

        if( frame.mType == RF_SYNC )
        {
            tiene_lo = false;
            tiene_mi = false;
            continue;
        }

        if( frame.mType == RF_BYTE )
        {
            if( frame.mData2 == 0 )
            {
                valor_lo = frame.mData1;
                muestra_inicio_trama = frame.mStartingSampleInclusive;
                tiene_lo = true;
            }
            else if( frame.mData2 == 1 && tiene_lo )
            {
                valor_mi = frame.mData1;
                tiene_mi = true;
            }
            else if( frame.mData2 == 2 && tiene_lo && tiene_mi )
            {
                char tiempo[ 128 ];
                AnalyzerHelpers::GetTimeString( muestra_inicio_trama, trigger_sample, sample_rate, tiempo, sizeof( tiempo ) );

                char lo_str[ 64 ], mi_str[ 64 ], hi_str[ 64 ], addr_str[ 64 ], dat_str[ 64 ];
                U64 addr = ( valor_mi << 8 ) | valor_lo;
                AnalyzerHelpers::GetNumberString( valor_lo, display_base, 8, lo_str, sizeof( lo_str ) );
                AnalyzerHelpers::GetNumberString( valor_mi, display_base, 8, mi_str, sizeof( mi_str ) );
                AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, hi_str, sizeof( hi_str ) );
                AnalyzerHelpers::GetNumberString( addr, display_base, 16, addr_str, sizeof( addr_str ) );
                AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, dat_str, sizeof( dat_str ) );

                U8 bytes_trama[ 3 ] = { ( U8 )valor_lo, ( U8 )valor_mi, ( U8 )frame.mData1 };
                char trinario[ 13 ];
                TrinarioDeBytes( bytes_trama, mSettings->mByteOrder, trinario );

                file_stream << tiempo << "," << lo_str << "," << mi_str << "," << hi_str << "," << addr_str << "," << dat_str
                            << "," << trinario << std::endl;

                tiene_lo = false;
                tiene_mi = false;
            }
        }

        if( UpdateExportProgressAndCheckForCancel( i, num_frames ) == true )
        {
            file_stream.close();
            return;
        }
    }

    file_stream.close();
}

void RFAnalyzerResults::GenerateFrameTabularText( U64 frame_index, DisplayBase display_base )
{
    ClearTabularText();
    Frame frame = GetFrame( frame_index );

    if( frame.mType == RF_SYNC )
    {
        AddTabularText( "SYNC" );
    }
    else
    {
        char numero[ 64 ];
        AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, numero, sizeof( numero ) );

        char binario[ 9 ];
        ByteToBinaryString( ( U8 )frame.mData1, binario, sizeof( binario ) );

        char texto[ 96 ];
        snprintf( texto, sizeof( texto ), "%s: %s [%s]", ByteName( frame.mData2 ), numero, binario );
        AddTabularText( texto );
    }
}

void RFAnalyzerResults::GeneratePacketTabularText( U64 packet_id, DisplayBase display_base )
{
    // no se usa
    ClearResultStrings();
    AddResultString( "no se usa" );
}

void RFAnalyzerResults::GenerateTransactionTabularText( U64 transaction_id, DisplayBase display_base )
{
    // no se usa
    ClearResultStrings();
    AddResultString( "no se usa" );
}
