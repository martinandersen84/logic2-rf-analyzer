#ifndef RF_ANALYZER_SETTINGS
#define RF_ANALYZER_SETTINGS

#include <AnalyzerSettings.h>
#include <AnalyzerTypes.h>
#include <memory>

// Orden en el que se arma cada byte a partir de los bits recibidos
enum RFByteOrder
{
    BYTE_ORDER_LIBRARY = 0,   // primer bit recibido = LSB (igual que rf_library / rfBuffer.Bytes)
    BYTE_ORDER_MSB_FIRST = 1  // primer bit recibido = MSB (orden "de aire", estilo rc-switch)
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
    U32 mMinPulseUs;    // periodo minimo de un pulso valido, en uS (rechazo de ruido)
    U32 mByteOrder;     // RFByteOrder
    bool mBitsEnTabla;  // emitir un FrameV2 por cada bit en la tabla de datos

  protected:
    std::unique_ptr<AnalyzerSettingInterfaceChannel> mInputChannelInterface;
    std::unique_ptr<AnalyzerSettingInterfaceInteger> mMinPulseInterface;
    std::unique_ptr<AnalyzerSettingInterfaceNumberList> mByteOrderInterface;
    std::unique_ptr<AnalyzerSettingInterfaceBool> mBitsEnTablaInterface;
};

#endif // RF_ANALYZER_SETTINGS
