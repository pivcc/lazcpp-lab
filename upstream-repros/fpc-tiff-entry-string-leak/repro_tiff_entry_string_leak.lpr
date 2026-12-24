program repro_tiff_entry_string_leak;
{$mode objfpc}{$H+}
uses
  SysUtils, Classes, FPImage, FPReadTIFF;

{ Minimal 176-byte baseline TIFF (II 42) where ImageDescription (tag 270)
  declares ASCII EntryCount = 65535 at offset 140 while only 36 bytes remain
  in the stream. TFPReaderTiff.ReadEntryString (fpreadtiff.pas:1735-1746)
  calls SetLength(Result, EntryCount - 1) and ignores the return value of
  s.Read(Result[1], EntryCount - 1), exposing 65,498 bytes of uninitialized
  heap memory in Img.ExtraValue['TiffImageDescription']. }
const
  BadTiff: array[0..175] of Byte = (
    $49,$49,$2a,$00,$08,$00,$00,$00,$0a,$00,$00,$01,$04,$00,$01,$00,
    $00,$00,$04,$00,$00,$00,$01,$01,$04,$00,$01,$00,$00,$00,$02,$00,
    $00,$00,$02,$01,$03,$00,$03,$00,$00,$00,$86,$00,$00,$00,$03,$01,
    $03,$00,$01,$00,$00,$00,$01,$00,$00,$00,$06,$01,$03,$00,$01,$00,
    $00,$00,$02,$00,$00,$00,$0e,$01,$02,$00,$ff,$ff,$00,$00,$8c,$00,
    $00,$00,$11,$01,$04,$00,$01,$00,$00,$00,$98,$00,$00,$00,$15,$01,
    $03,$00,$01,$00,$00,$00,$03,$00,$00,$00,$16,$01,$04,$00,$01,$00,
    $00,$00,$02,$00,$00,$00,$17,$01,$04,$00,$01,$00,$00,$00,$18,$00,
    $00,$00,$00,$00,$00,$00,$08,$00,$08,$00,$08,$00,$68,$65,$6c,$6c,
    $6f,$21,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,
    $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  );

  { Valid 4x2 RGB TIFF with ImageDescription = 'hello!' (7 bytes incl. NUL) }
  GoodTiff: array[0..175] of Byte = (
    $49,$49,$2a,$00,$08,$00,$00,$00,$0a,$00,$00,$01,$04,$00,$01,$00,
    $00,$00,$04,$00,$00,$00,$01,$01,$04,$00,$01,$00,$00,$00,$02,$00,
    $00,$00,$02,$01,$03,$00,$03,$00,$00,$00,$86,$00,$00,$00,$03,$01,
    $03,$00,$01,$00,$00,$00,$01,$00,$00,$00,$06,$01,$03,$00,$01,$00,
    $00,$00,$02,$00,$00,$00,$0e,$01,$02,$00,$07,$00,$00,$00,$8c,$00,
    $00,$00,$11,$01,$04,$00,$01,$00,$00,$00,$98,$00,$00,$00,$15,$01,
    $03,$00,$01,$00,$00,$00,$03,$00,$00,$00,$16,$01,$04,$00,$01,$00,
    $00,$00,$02,$00,$00,$00,$17,$01,$04,$00,$01,$00,$00,$00,$18,$00,
    $00,$00,$00,$00,$00,$00,$08,$00,$08,$00,$08,$00,$68,$65,$6c,$6c,
    $6f,$21,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,
    $00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00,$00
  );

procedure RunCase(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderTIFF;
  K, NonZero: Integer;
  V: string;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderTIFF.Create;
  try
    MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    try
      Img.LoadFromStream(MS, R);
      WriteLn(LabelStr, ': OK input_len=', Length(Data), ' extras=', Img.ExtraCount);
      for K := 0 to Img.ExtraCount - 1 do
      begin
        if Img.ExtraKey[K] = 'TiffImageDescription' then
        begin
          V := Img.ExtraValue[K];
          NonZero := 0;
          if Length(V) > 40 then
            for NonZero := 41 to Length(V) do
              if V[NonZero] <> #0 then Break;
          WriteLn('  ', Img.ExtraKey[K], ' len=', Length(V), ' first_nonzero_after_40=', NonZero);
        end;
      end;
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
  RunCase('BAD', BadTiff);
  RunCase('GOOD', GoodTiff);
end.
