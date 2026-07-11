#include "RFAnalyzerSettings.h"
#include <AnalyzerHelpers.h>

RFAnalyzerSettings::RFAnalyzerSettings()
    : mInputChannel( UNDEFINED_CHANNEL ), mMinPulseUs( 300 ), mByteOrder( BYTE_ORDER_LIBRARY ), mBitsEnTabla( true )
{
    mInputChannelInterface.reset( new AnalyzerSettingInterfaceChannel() );
    mInputChannelInterface->SetTitleAndTooltip( "RF", "Canal con la salida de datos del receptor RF" );
    mInputChannelInterface->SetChannel( mInputChannel );

    mMinPulseInterface.reset( new AnalyzerSettingInterfaceInteger() );
    mMinPulseInterface->SetTitleAndTooltip( "Pulso minimo (uS)",
                                            "Periodo minimo de un pulso valido en microsegundos. "
                                            "Pulsos mas cortos se descartan como ruido. rf_library usa 300uS." );
    mMinPulseInterface->SetMin( 20 );
    mMinPulseInterface->SetMax( 100000 );
    mMinPulseInterface->SetInteger( mMinPulseUs );

    mByteOrderInterface.reset( new AnalyzerSettingInterfaceNumberList() );
    mByteOrderInterface->SetTitleAndTooltip( "Orden de bits", "Como se arma cada byte a partir de los bits recibidos" );
    mByteOrderInterface->AddNumber( BYTE_ORDER_LIBRARY, "rf_library (primer bit = LSB)",
                                    "Igual que rfBuffer.Bytes.Lo/Mi/Hi de la libreria rf_library de IDEAA Lab" );
    mByteOrderInterface->AddNumber( BYTE_ORDER_MSB_FIRST, "Orden de aire (primer bit = MSB)",
                                    "El primer bit recibido es el bit mas significativo (estilo rc-switch / Flipper)" );
    mByteOrderInterface->SetNumber( mByteOrder );

    mBitsEnTablaInterface.reset( new AnalyzerSettingInterfaceBool() );
    mBitsEnTablaInterface->SetTitleAndTooltip( "Bits en la tabla", "" );
    mBitsEnTablaInterface->SetCheckBoxText( "Mostrar cada bit como fila en la tabla de datos" );
    mBitsEnTablaInterface->SetValue( mBitsEnTabla );

    AddInterface( mInputChannelInterface.get() );
    AddInterface( mMinPulseInterface.get() );
    AddInterface( mByteOrderInterface.get() );
    AddInterface( mBitsEnTablaInterface.get() );

    AddExportOption( 0, "Exportar como archivo text/csv" );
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
    mBitsEnTabla = mBitsEnTablaInterface->GetValue();

    ClearChannels();
    AddChannel( mInputChannel, "RF", true );

    return true;
}

void RFAnalyzerSettings::UpdateInterfacesFromSettings()
{
    mInputChannelInterface->SetChannel( mInputChannel );
    mMinPulseInterface->SetInteger( mMinPulseUs );
    mByteOrderInterface->SetNumber( mByteOrder );
    mBitsEnTablaInterface->SetValue( mBitsEnTabla );
}

void RFAnalyzerSettings::LoadSettings( const char* settings )
{
    SimpleArchive text_archive;
    text_archive.SetString( settings );

    text_archive >> mInputChannel;
    text_archive >> mMinPulseUs;
    text_archive >> mByteOrder;
    text_archive >> mBitsEnTabla;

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
    text_archive << mBitsEnTabla;

    return SetReturnString( text_archive.GetString() );
}
