program repro_psd_resource_name_oob;
{$mode objfpc}{$H+}
uses
  {$IFDEF USE_CMEM}cmem,{$ENDIF}
  SysUtils, Classes, FPImage, FPReadPSD;

{ 96-byte 4x2 8-bit RGB PSD with a 32-byte 8BIM $03ED resource block.
  Caught by lazcpp-lab Valgrind CI 51536273529 (reader_10_v-1.log):
  In TFPReaderPSD.InternalRead.ReadResourceBlocks (fpreadpsd.pas:347-348),
  `blockName := curBlock^.Name;` assigns a single AnsiChar to a ShortString,
  causing fpc_chararray_to_shortstr -> IndexByte to scan 16 bytes at a time
  past the end of the 32-byte blockData heap allocation.
  (Line 374 also increments uninitialized curBlockData on a non-'8BIM' block.) }
const
  PsdWithRes: array[0..95] of Byte = (
    $38,$42,$50,$53,$00,$01, 0,0,0,0,0,0,
    $00,$03,                 // channels = 3
    $00,$00,$00,$02,         // height = 2
    $00,$00,$00,$04,         // width = 4
    $00,$08,                 // depth = 8
    $00,$03,                 // mode = RGB
    $00,$00,$00,$00,         // color mode len = 0
    $00,$00,$00,$20,         // image resources len = 32
    $38,$42,$49,$4d,$03,$ed,$00,$00,$00,$00,$00,$10,
    $00,$48,$00,$00,$00,$01,$00,$01,$00,$48,$00,$00,$00,$01,
    $00,$00,$00,$00,         // layer & mask len = 0
    $00,$00,                 // compression = 0 (raw)
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0
  );

  { Block 1 (id $03EE, dataSize=12) advances to offset 24; Block 2 sits at bytes 24..31
    with NameLen=1 and Name=$41 right at the end of the 32-byte blockData heap buffer.
    `blockName := curBlock^.Name;` scans past byte 32 via IndexByte (16-byte SIMD read). }
  PsdNoNulRes: array[0..95] of Byte = (
    $38,$42,$50,$53,$00,$01, 0,0,0,0,0,0,
    $00,$03, $00,$00,$00,$02, $00,$00,$00,$04, $00,$08, $00,$03,
    $00,$00,$00,$00,
    $00,$00,$00,$20,         // image resources len = 32
    $38,$42,$49,$4d,$03,$ee,$00,$00,$00,$00,$00,$0c, // block 1: id=$03EE, NameLen=0, dataSize=12
    $01,$02,$03,$04,$05,$06,$07,$08,$09,$0a,$0b,$0c, // 12 bytes -> offset 24
    $38,$42,$49,$4d,$03,$ee,$01,$41,                 // block 2 at 24..31: NameLen=1, Name='A' (no NUL!)
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
  );

procedure RunCase(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderPSD;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderPSD.Create;
  try
    MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    try
      Img.LoadFromStream(MS, R);
      WriteLn(LabelStr, ': OK ', Img.Width, 'x', Img.Height);
    except
      on E: Exception do
        WriteLn(LabelStr, ': EXC ', E.ClassName, ': ', E.Message);
    end;
  finally
    R.Free;
    Img.Free;
    MS.Free;
  end;
end;

begin
  RunCase('NONUL', PsdNoNulRes);
  RunCase('GOOD', PsdWithRes);
end.
