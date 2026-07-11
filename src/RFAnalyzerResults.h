#ifndef RF_ANALYZER_RESULTS
#define RF_ANALYZER_RESULTS

#include <AnalyzerResults.h>

// Tipos de frame que genera el analizador (campo mType de Frame)
enum RFFrameType
{
    RF_SYNC = 0, // pulso de sincronismo. mData1 = periodo del pulso en uS
    RF_BYTE = 1  // byte completo (8 bits). mData1 = valor del byte, mData2 = indice (0=Lo, 1=Mi, 2=Hi)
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

  protected: // vars
    RFAnalyzerSettings* mSettings;
    RFAnalyzer* mAnalyzer;
};

#endif // RF_ANALYZER_RESULTS
