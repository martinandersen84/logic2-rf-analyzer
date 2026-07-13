#ifndef RF_ANALYZER_RESULTS
#define RF_ANALYZER_RESULTS

#include <AnalyzerResults.h>

// Frame types produced by the analyzer (Frame.mType field)
enum RFFrameType
{
    RF_SYNC = 0, // sync pulse. mData1 = pulse period in us
    RF_BYTE = 1  // complete byte (8 bits). mData1 = byte value, mData2 = index (0=Lo, 1=Mi, 2=Hi)
};

class RFAnalyzer;
class RFAnalyzerSettings;

class RFAnalyzerResults : public AnalyzerResults
{
  public:
    RFAnalyzerResults( RFAnalyzer* analyzer, RFAnalyzerSettings* settings );
    virtual ~RFAnalyzerResults();

    virtual void GenerateBubbleText( U64 frame_index, Channel& channel, DisplayBase display_base );
    virtual void GenerateExportFile( const char* file, DisplayBase display_base, U32 export_type_user_id );

    virtual void GenerateFrameTabularText( U64 frame_index, DisplayBase display_base );
    virtual void GeneratePacketTabularText( U64 packet_id, DisplayBase display_base );
    virtual void GenerateTransactionTabularText( U64 transaction_id, DisplayBase display_base );

    static const char* ByteName( U64 index );
    static void ByteToBinaryString( U8 value, char* result, U32 result_max_length );

    // converts a bit pair (in reception order) to its ternary symbol using the
    // PT2262 convention: 00 = '0', 11 = '1', 01 = 'F' (floating pin)
    static char BitPairToTernary( U8 first, U8 second );

    // builds the 12-symbol ternary string of a frame from its 3 bytes, undoing the
    // bit order they were assembled with. result: at least 13 chars
    static void TernaryFromBytes( const U8 bytes[ 3 ], U32 byte_order, char* result );

  protected: // vars
    RFAnalyzerSettings* mSettings;
    RFAnalyzer* mAnalyzer;
};

#endif // RF_ANALYZER_RESULTS
