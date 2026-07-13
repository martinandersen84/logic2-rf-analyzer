#include "RFAnalyzerSettings.h"
#include <AnalyzerHelpers.h>

RFAnalyzerSettings::RFAnalyzerSettings()
    : mInputChannel( UNDEFINED_CHANNEL ), mMinPulseUs( 300 ), mByteOrder( BYTE_ORDER_LIBRARY ), mBitsInTable( true )
{
    mInputChannelInterface.reset( new AnalyzerSettingInterfaceChannel() );
    mInputChannelInterface->SetTitleAndTooltip( "RF", "Channel with the RF receiver data output" );
    mInputChannelInterface->SetChannel( mInputChannel );

    mMinPulseInterface.reset( new AnalyzerSettingInterfaceInteger() );
    mMinPulseInterface->SetTitleAndTooltip( "Min pulse (us)",
                                            "Minimum period of a valid pulse in microseconds. "
                                            "Shorter pulses are discarded as noise. rf_library uses 300us." );
    mMinPulseInterface->SetMin( 20 );
    mMinPulseInterface->SetMax( 100000 );
    mMinPulseInterface->SetInteger( mMinPulseUs );

    mByteOrderInterface.reset( new AnalyzerSettingInterfaceNumberList() );
    mByteOrderInterface->SetTitleAndTooltip( "Bit order", "How each byte is assembled from the received bits" );
    mByteOrderInterface->AddNumber( BYTE_ORDER_LIBRARY, "rf_library (first bit = LSB)",
                                    "Same as rfBuffer.Bytes.Lo/Mi/Hi in IDEAA Lab's rf_library" );
    mByteOrderInterface->AddNumber( BYTE_ORDER_MSB_FIRST, "Over-the-air (first bit = MSB)",
                                    "The first received bit is the most significant bit (rc-switch / Flipper style)" );
    mByteOrderInterface->SetNumber( mByteOrder );

    mBitsInTableInterface.reset( new AnalyzerSettingInterfaceBool() );
    mBitsInTableInterface->SetTitleAndTooltip( "Bits in table", "" );
    mBitsInTableInterface->SetCheckBoxText( "Show each bit as a row in the data table" );
    mBitsInTableInterface->SetValue( mBitsInTable );

    AddInterface( mInputChannelInterface.get() );
    AddInterface( mMinPulseInterface.get() );
    AddInterface( mByteOrderInterface.get() );
    AddInterface( mBitsInTableInterface.get() );

    AddExportOption( 0, "Export as text/csv file" );
    AddExportExtension( 0, "text", "txt" );
    AddExportExtension( 0, "csv", "csv" );

    ClearChannels();
    AddChannel( mInputChannel, "RF", false );
}

RFAnalyzerSettings::~RFAnalyzerSettings()
{
}

bool RFAnalyzerSettings::SetSettingsFromInterfaces()
{
    mInputChannel = mInputChannelInterface->GetChannel();
    mMinPulseUs = mMinPulseInterface->GetInteger();
    mByteOrder = ( U32 )mByteOrderInterface->GetNumber();
    mBitsInTable = mBitsInTableInterface->GetValue();

    ClearChannels();
    AddChannel( mInputChannel, "RF", true );

    return true;
}

void RFAnalyzerSettings::UpdateInterfacesFromSettings()
{
    mInputChannelInterface->SetChannel( mInputChannel );
    mMinPulseInterface->SetInteger( mMinPulseUs );
    mByteOrderInterface->SetNumber( mByteOrder );
    mBitsInTableInterface->SetValue( mBitsInTable );
}

void RFAnalyzerSettings::LoadSettings( const char* settings )
{
    SimpleArchive text_archive;
    text_archive.SetString( settings );

    text_archive >> mInputChannel;
    text_archive >> mMinPulseUs;
    text_archive >> mByteOrder;
    text_archive >> mBitsInTable;

    ClearChannels();
    AddChannel( mInputChannel, "RF", true );

    UpdateInterfacesFromSettings();
}

const char* RFAnalyzerSettings::SaveSettings()
{
    SimpleArchive text_archive;

    text_archive << mInputChannel;
    text_archive << mMinPulseUs;
    text_archive << mByteOrder;
    text_archive << mBitsInTable;

    return SetReturnString( text_archive.GetString() );
}
