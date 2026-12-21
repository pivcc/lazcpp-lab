program repro_gif_lzw;
{$mode objfpc}{$H+}
uses
  Classes, SysUtils, FPimage, FPReadGif;

procedure LoadBytes(const LabelStr: string; const Data: array of Byte);
var
  MS: TMemoryStream;
  Img: TFPMemoryImage;
  R: TFPReaderGif;
begin
  MS := TMemoryStream.Create;
  Img := TFPMemoryImage.Create(0, 0);
  R := TFPReaderGif.Create;
  try
    MS.WriteBuffer(Data[0], Length(Data));
    MS.Position := 0;
    try
      Img.LoadFromStream(MS, R);
      Writeln(LabelStr, ': LOADED ', Img.Width, 'x', Img.Height);
    except
      on E: Exception do
        Writeln(LabelStr, ': EXCEPTION ', E.ClassName, ': ', E.Message);
    end;
  finally
    R.Free;
    Img.Free;
    MS.Free;
  end;
end;

const
  // 57-byte GIF89a: 1x1, FInitialCodeSize=2 (ClearCode=4, EOI=5, FreeCode=6),
  // 2-byte LZW payload (0xB7, 0x01).
  // OldCode=4096 path accepts Code=FreeCode(6) (reads uninitialized Suffix[6], sets OldCode:=6),
  // then inner loop ignores UnpackedSize=0 and follows uninitialized Prefix[6] when Code=6 again.
  GIF_LZW_UNINIT: array[0..56] of Byte = (
    $47,$49,$46,$38,$39,$61,$01,$00,$01,$00,$88,$00,$00,$00,$00,$FF,
    $FF,$FF,$7F,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,$FF,
    $FF,$FF,$FF,$FF,$FF,$00,$00,$00,$00,$2C,$00,$00,$00,$00,$01,$00,
    $01,$00,$00,$02,$02,$B7,$01,$00,$3B
  );

  // 24-byte GIF89a: Plain Text Extension ($21 $01) truncated before $00 terminator.
  // Hangs in SkipBlock on FPC 3.2.2 (fixed in FPC main).
  GIF_SKIP_PLAIN: array[0..23] of Byte = (
    $47,$49,$46,$38,$39,$61,$01,$00,$01,$00,$80,$00,$00,$00,$00,$00,
    $02,$02,$44,$BE,$21,$01,$00,$3B
  );

  // 34-byte GIF89a: Application Extension ($21 $FF) truncated before $00 terminator.
  // Hangs in SkipBlock on FPC 3.2.2 (fixed in FPC main).
  GIF_SKIP_APP: array[0..33] of Byte = (
    $47,$49,$46,$38,$39,$61,$01,$00,$03,$00,$00,$00,$00,$00,$00,$02,
    $00,$00,$00,$00,$00,$00,$00,$21,$FF,$FF,$00,$00,$01,$02,$44,$01,
    $00,$3B
  );

var
  Mode: string;
begin
  Mode := '';
  if ParamCount >= 1 then Mode := ParamStr(1);
  if Mode = 'lzw' then
    LoadBytes('FPC_GIF_LZW_57B', GIF_LZW_UNINIT)
  else if Mode = 'skip_plain' then
    LoadBytes('FPC_GIF_SKIP_PLAIN_24B', GIF_SKIP_PLAIN)
  else if Mode = 'skip_app' then
    LoadBytes('FPC_GIF_SKIP_APP_34B', GIF_SKIP_APP)
  else
  begin
    Writeln('Usage: repro_gif_lzw lzw|skip_plain|skip_app');
    Halt(2);
  end;
end.
