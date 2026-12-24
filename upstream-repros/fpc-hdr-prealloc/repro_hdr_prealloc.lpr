program repro_hdr_prealloc;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadHDR;

{ Radiance HDR pre-allocation DoS caught by lazcpp-lab fuzz_fcl_image_criot
  (HDR ORACLE_SLOW, iter=583, 60 bytes -> 288 ms).
  TFPReaderHDR.InternalRead (packages/fcl-image/src/fpreadhdr.pas:252-261) calls
  Img.SetSize(lWidth, lHeight) and SetLength(lPixels, lFastCount) without
  checking that the remaining stream contains enough bytes for the declared
  scanlines (at least 4 bytes/scanline for width=1, or 8 bytes/scanline for
  width>1). }

function BuildHdr(const Header: AnsiString; const Payload: array of Byte): TBytes;
var
  H, P: Integer;
begin
  H := Length(Header);
  P := Length(Payload);
  SetLength(Result, H + P);
  if H > 0 then Move(Header[1], Result[0], H);
  if P > 0 then Move(Payload[0], Result[H], P);
end;

function BuildHdrEmpty(const Header: AnsiString): TBytes;
var
  H: Integer;
begin
  H := Length(Header);
  SetLength(Result, H);
  if H > 0 then Move(Header[1], Result[0], H);
end;

procedure RunCase(const LabelStr: string; const Data: TBytes);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderHDR;
  T0, Dt: QWord;
  PeakBefore, PeakAfter: SizeUInt;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderHDR.Create;
  try
    if Length(Data) > 0 then
      MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    PeakBefore := GetFPCHeapStatus.MaxHeapUsed;
    T0 := GetTickCount64;
    try
      Img.LoadFromStream(MS, R);
      Dt := GetTickCount64 - T0;
      PeakAfter := GetFPCHeapStatus.MaxHeapUsed;
      WriteLn(LabelStr, ': OK ', Img.Width, 'x', Img.Height,
        ' in=', Length(Data), 'B ms=', Dt,
        ' max_heap_before=', PeakBefore, ' max_heap_after=', PeakAfter);
    except
      on E: Exception do
      begin
        Dt := GetTickCount64 - T0;
        PeakAfter := GetFPCHeapStatus.MaxHeapUsed;
        WriteLn(LabelStr, ': EXC ', E.ClassName, ': ', E.Message,
          ' in=', Length(Data), 'B ms=', Dt,
          ' max_heap_before=', PeakBefore, ' max_heap_after=', PeakAfter);
      end;
    end;
  finally
    R.Free;
    Img.Free;
    MS.Free;
  end;
end;

const
  Zero8: array[0..7] of Byte = (0, 0, 0, 0, 0, 0, 0, 0);
  { Valid 2x2 flat RGBE pixels (4 pixels * 4 bytes = 16 bytes) }
  GoodPixels: array[0..15] of Byte = (
    128,   0,   0, 128,
      0, 128,   0, 128,
      0,   0, 128, 128,
    128, 128, 128, 128
  );

begin
  { Exact 60-byte hit from fuzz_fcl_image_criot (HDR_ORACLE_SLOW_288ms_583.bin):
    4 x 16,777,216 = 67,108,864 pixels -> allocates & zeros 512 MiB before
    failing on scanline 0 pixel 2 with 'Unexpected end of HDR data'. }
  RunCase('BAD_CAUGHT',
    BuildHdr('#?RADIANCE'#10'FORMAT=32-bit_rle_rgbe'#10#10'-Y 16777216 +X 4'#10, Zero8));

  { 52-byte header with 0 payload bytes -> still allocates & zeros 512 MiB. }
  RunCase('BAD_EMPTY',
    BuildHdrEmpty('#?RADIANCE'#10'FORMAT=32-bit_rle_rgbe'#10#10'-Y 67108864 +X 1'#10));

  { 25-byte short-magic header with 0 payload bytes -> 512 MiB allocation. }
  RunCase('BAD_SHORT_MAGIC',
    BuildHdrEmpty('#?RGBE'#10#10'-Y 16777216 +X 4'#10));

  { Valid 2x2 flat RGBE control. }
  RunCase('GOOD',
    BuildHdr('#?RADIANCE'#10'FORMAT=32-bit_rle_rgbe'#10#10'-Y 2 +X 2'#10, GoodPixels));
end.
