#ifndef RF_ANALYZER_SETTINGS
#define RF_ANALYZER_SETTINGS

#include <AnalyzerSettings.h>
#include <AnalyzerTypes.h>
#include <memory>

// Order in which each byte is assembled from the received bits
enum RFByteOrder
{
    BYTE_ORDER_LIBRARY = 0,   // first received bit = LSB (same as rf_library / rfBuffer.Bytes)
    BYTE_ORDER_MSB_FIRST = 1  // first received bit = MSB ("over-the-air" order, rc-switch style)
};

class RFAnalyzerSettings : public AnalyzerSettings
{
  public:
    RFAnalyzerSettings();
    virtual ~RFAnalyzerSettings();

    virtual bool SetSettingsFromInterfaces();
    void UpdateInterfacesFromSettings();
    virtual void LoadSettings( const char* settings );
    virtual const char* SaveSettings();

    Channel mInputChannel;
    U32 mMinPulseUs;    // minimum period of a valid pulse, in us (noise rejection)
    U32 mByteOrder;     // RFByteOrder
    bool mBitsInTable;  // emit one FrameV2 per bit in the data table

  protected:
    std::unique_ptr<AnalyzerSettingInterfaceChannel> mInputChannelInterface;
    std::unique_ptr<AnalyzerSettingInterfaceInteger> mMinPulseInterface;
    std::unique_ptr<AnalyzerSettingInterfaceNumberList> mByteOrderInterface;
    std::unique_ptr<AnalyzerSettingInterfaceBool> mBitsInTableInterface;
};

#endif // RF_ANALYZER_SETTINGS
