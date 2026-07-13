/*
 * Stubs for the Logic 2 APIs (FrameV2) that the SDK testlib does not implement.
 * The tests verify decoding through the V1 Frames and the markers; the FrameV2
 * objects carry the same values, so here they are no-ops.
 */

#include <Analyzer.h>
#include <AnalyzerResults.h>

FrameV2::FrameV2() : mInternals( nullptr )
{
}

FrameV2::~FrameV2()
{
}

void FrameV2::AddString( const char* key, const char* value )
{
}

void FrameV2::AddDouble( const char* key, double value )
{
}

void FrameV2::AddInteger( const char* key, S64 value )
{
}

void FrameV2::AddBoolean( const char* key, bool value )
{
}

void FrameV2::AddByte( const char* key, U8 value )
{
}

void FrameV2::AddByteArray( const char* key, const U8* data, U64 length )
{
}

void AnalyzerResults::AddFrameV2( const FrameV2& frame, const char* type, U64 starting_sample, U64 ending_sample )
{
}

void Analyzer::UseFrameV2()
{
}
