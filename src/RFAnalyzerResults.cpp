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

char RFAnalyzerResults::BitPairToTernary( U8 first, U8 second )
{
    if( first == 0 && second == 0 )
        return '0';
    if( first == 1 && second == 1 )
        return '1';
    if( first == 0 && second == 1 )
        return 'F';
    return '?';
}

void RFAnalyzerResults::TernaryFromBytes( const U8 bytes[ 3 ], U32 byte_order, char* result )
{
    U8 bits[ 24 ];
    for( U32 b = 0; b < 3; b++ )
    {
        for( U32 j = 0; j < 8; j++ )
        {
            if( byte_order == BYTE_ORDER_LIBRARY )
                bits[ b * 8 + j ] = ( bytes[ b ] >> j ) & 1; // byte bit j = received bit j
            else
                bits[ b * 8 + j ] = ( bytes[ b ] >> ( 7 - j ) ) & 1; // first received bit = MSB
        }
    }

    for( U32 p = 0; p < 12; p++ )
        result[ p ] = BitPairToTernary( bits[ p * 2 ], bits[ p * 2 + 1 ] );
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
        char period[ 32 ];
        snprintf( period, sizeof( period ), "SYNC (%llu us)", ( unsigned long long )frame.mData1 );

        AddResultString( "S" );
        AddResultString( "SYNC" );
        AddResultString( period );
    }
    else // RF_BYTE
    {
        char number[ 64 ];
        AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, number, sizeof( number ) );

        char binary[ 9 ];
        ByteToBinaryString( ( U8 )frame.mData1, binary, sizeof( binary ) );

        const char* name = ByteName( frame.mData2 );

        char short_text[ 80 ];
        char long_text[ 96 ];
        snprintf( short_text, sizeof( short_text ), "%s: %s", name, number );
        snprintf( long_text, sizeof( long_text ), "%s: %s [%s]", name, number, binary );

        AddResultString( number );
        AddResultString( short_text );
        AddResultString( long_text );
    }
}

void RFAnalyzerResults::GenerateExportFile( const char* file, DisplayBase display_base, U32 export_type_user_id )
{
    std::ofstream file_stream( file, std::ios::out );

    U64 trigger_sample = mAnalyzer->GetTriggerSample();
    U32 sample_rate = mAnalyzer->GetSampleRate();

    file_stream << "Time [s],Lo,Mi,Hi,Addr,Dat,Ternary" << std::endl;

    U64 num_frames = GetNumFrames();

    // bytes arrive in Lo, Mi, Hi order; the whole frame is exported once Hi is complete
    bool has_lo = false, has_mi = false;
    U64 value_lo = 0, value_mi = 0;
    U64 frame_start_sample = 0;

    for( U64 i = 0; i < num_frames; i++ )
    {
        Frame frame = GetFrame( i );

        if( frame.mType == RF_SYNC )
        {
            has_lo = false;
            has_mi = false;
            continue;
        }

        if( frame.mType == RF_BYTE )
        {
            if( frame.mData2 == 0 )
            {
                value_lo = frame.mData1;
                frame_start_sample = frame.mStartingSampleInclusive;
                has_lo = true;
            }
            else if( frame.mData2 == 1 && has_lo )
            {
                value_mi = frame.mData1;
                has_mi = true;
            }
            else if( frame.mData2 == 2 && has_lo && has_mi )
            {
                char time[ 128 ];
                AnalyzerHelpers::GetTimeString( frame_start_sample, trigger_sample, sample_rate, time, sizeof( time ) );

                char lo_str[ 64 ], mi_str[ 64 ], hi_str[ 64 ], addr_str[ 64 ], dat_str[ 64 ];
                U64 addr = ( value_mi << 8 ) | value_lo;
                AnalyzerHelpers::GetNumberString( value_lo, display_base, 8, lo_str, sizeof( lo_str ) );
                AnalyzerHelpers::GetNumberString( value_mi, display_base, 8, mi_str, sizeof( mi_str ) );
                AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, hi_str, sizeof( hi_str ) );
                AnalyzerHelpers::GetNumberString( addr, display_base, 16, addr_str, sizeof( addr_str ) );
                AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, dat_str, sizeof( dat_str ) );

                U8 frame_bytes[ 3 ] = { ( U8 )value_lo, ( U8 )value_mi, ( U8 )frame.mData1 };
                char ternary[ 13 ];
                TernaryFromBytes( frame_bytes, mSettings->mByteOrder, ternary );

                file_stream << time << "," << lo_str << "," << mi_str << "," << hi_str << "," << addr_str << "," << dat_str
                            << "," << ternary << std::endl;

                has_lo = false;
                has_mi = false;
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
        char number[ 64 ];
        AnalyzerHelpers::GetNumberString( frame.mData1, display_base, 8, number, sizeof( number ) );

        char binary[ 9 ];
        ByteToBinaryString( ( U8 )frame.mData1, binary, sizeof( binary ) );

        char text[ 96 ];
        snprintf( text, sizeof( text ), "%s: %s [%s]", ByteName( frame.mData2 ), number, binary );
        AddTabularText( text );
    }
}

void RFAnalyzerResults::GeneratePacketTabularText( U64 packet_id, DisplayBase display_base )
{
    // unused
    ClearResultStrings();
    AddResultString( "unused" );
}

void RFAnalyzerResults::GenerateTransactionTabularText( U64 transaction_id, DisplayBase display_base )
{
    // unused
    ClearResultStrings();
    AddResultString( "unused" );
}
