program fuzz_fcl_image_criot;
{$mode objfpc}{$H+}
uses
  {$IFDEF USE_CMEM}cmem,{$ENDIF}
  SysUtils, Classes, FPImage,
  FPReadBMP, FPReadDDS, FPReadGIF, FPReadHDR, FPReadICO,
  FPReadJPEG, FPReadPCX, FPReadPNG, FPReadPNM, FPReadPSD, FPReadQOI,
  FPReadTGA, FPReadTIFF, FPReadWebP, FPReadXPM, FPReadXWD;

var
  SeedBuf: array[0..4095] of Byte;
  CurIter: Integer;
  SeedVariant: Integer;
  RngState: UInt64;

{$PUSH}{$Q-}{$R-}
function NextU64: UInt64;
begin
  RngState := RngState xor (RngState shl 13);
  RngState := RngState xor (RngState shr 7);
  RngState := RngState xor (RngState shl 17);
  Result := RngState;
end;
{$POP}

function NextInt(N: Integer): Integer;
begin
  if N <= 0 then Exit(0);
  Result := Integer(NextU64 mod UInt64(N));
end;

procedure MakeReader(Idx: Integer; out R: TFPCustomImageReader; out Name: string);
begin
  case Idx of
    0:  begin R := TFPReaderBMP.Create;   Name := 'BMP';  end;
    1:  begin R := TFPReaderDDS.Create;   Name := 'DDS';  end;
    2:  begin R := TFPReaderGIF.Create;   Name := 'GIF';  end;
    3:  begin R := TFPReaderHDR.Create;   Name := 'HDR';  end;
    5:  begin R := TFPReaderICO.Create;   Name := 'ICO';  end;
    6:  begin R := TFPReaderJPEG.Create;  Name := 'JPEG'; end;
    7:  begin R := TFPReaderPCX.Create;   Name := 'PCX';  end;
    8:  begin R := TFPReaderPNG.Create;   Name := 'PNG';  end;
    9:  begin R := TFPReaderPNM.Create;   Name := 'PNM';  end;
    10: begin R := TFPReaderPSD.Create;   Name := 'PSD';  end;
    11: begin R := TFPReaderQOI.Create;   Name := 'QOI';  end;
    12: begin R := TFPReaderTarga.Create; Name := 'TGA';  end;
    13: begin R := TFPReaderTIFF.Create;  Name := 'TIFF'; end;
    14: begin R := TFPReaderWebP.Create;  Name := 'WEBP'; end;
    15: begin R := TFPReaderXPM.Create;   Name := 'XPM';  end;
    16: begin R := TFPReaderXWD.Create;   Name := 'XWD';  end;
  else
    R := nil; Name := '?';
  end;
end;

procedure PutBytes(var Len: Integer; const B: array of Byte);
var I: Integer;
begin
  Len := Length(B);
  for I := 0 to High(B) do SeedBuf[I] := B[I];
end;

procedure PutStr(var Len: Integer; const S: AnsiString);
var I: Integer;
begin
  Len := Length(S);
  for I := 1 to Length(S) do SeedBuf[I - 1] := Byte(S[I]);
end;

procedure AppendByte(var Len: Integer; V: Byte);
begin
  if Len < Length(SeedBuf) then begin SeedBuf[Len] := V; Inc(Len); end;
end;

procedure AppendU16LE(var Len: Integer; V: Word);
begin
  AppendByte(Len, Byte(V and $FF));
  AppendByte(Len, Byte((V shr 8) and $FF));
end;

procedure AppendU32LE(var Len: Integer; V: LongWord);
begin
  AppendByte(Len, Byte(V and $FF));
  AppendByte(Len, Byte((V shr 8) and $FF));
  AppendByte(Len, Byte((V shr 16) and $FF));
  AppendByte(Len, Byte((V shr 24) and $FF));
end;

procedure AppendU64LE(var Len: Integer; V: QWord);
begin
  AppendU32LE(Len, LongWord(V and $FFFFFFFF));
  AppendU32LE(Len, LongWord((V shr 32) and $FFFFFFFF));
end;

procedure AppendU16BE(var Len: Integer; V: Word);
begin
  AppendByte(Len, Byte((V shr 8) and $FF));
  AppendByte(Len, Byte(V and $FF));
end;

procedure AppendU32BE(var Len: Integer; V: LongWord);
begin
  AppendByte(Len, Byte((V shr 24) and $FF));
  AppendByte(Len, Byte((V shr 16) and $FF));
  AppendByte(Len, Byte((V shr 8) and $FF));
  AppendByte(Len, Byte(V and $FF));
end;

procedure AppendAscii(var Len: Integer; const S: AnsiString);
var I: Integer;
begin
  for I := 1 to Length(S) do AppendByte(Len, Byte(S[I]));
end;

procedure AppendTagLE(var Len: Integer; Tag, Typ: Word; Cnt, Val: LongWord);
begin
  AppendU16LE(Len, Tag);
  AppendU16LE(Len, Typ);
  AppendU32LE(Len, Cnt);
  AppendU32LE(Len, Val);
end;

procedure AppendBigTagLE(var Len: Integer; Tag, Typ: Word; Cnt, Val: QWord);
begin
  AppendU16LE(Len, Tag);
  AppendU16LE(Len, Typ);
  AppendU64LE(Len, Cnt);
  AppendU64LE(Len, Val);
end;

procedure SeedPCX(out Len: Integer);
begin
  FillChar(SeedBuf, 256, 0);
  // Valid 128-byte PCX 4x2 24bpp (3 planes, BytesPerLine=4, PaletteType=1)
  SeedBuf[0] := $0A; // ZSoft PCX magic
  SeedBuf[1] := 5;   // version 3.0
  SeedBuf[2] := 1;   // RLE encoding
  SeedBuf[3] := 8;   // 8 bits/plane
  SeedBuf[8] := 3;   // XMax = 3 (Width = 4)
  SeedBuf[10] := 1;  // YMax = 1 (Height = 2)
  SeedBuf[12] := 72; // HDpi
  SeedBuf[14] := 72; // VDpi
  SeedBuf[65] := 3;  // ColorPlanes = 3
  SeedBuf[66] := 4;  // BytesPerLine = 4
  SeedBuf[68] := 1;  // PaletteType = 1 (color)
  Len := 128 + 24;   // 2 scanlines * 3 planes * 4 bytes
end;

procedure SeedPSD(out Len: Integer);
var ResStart: Integer;
begin
  FillChar(SeedBuf, 256, 0);
  Len := 0;
  // Valid 8BPS v1 4x2 8-bit RGB
  AppendAscii(Len, '8BPS');
  AppendU16BE(Len, 1);        // version 1
  Len := Len + 6;             // reserved
  AppendU16BE(Len, 3);        // channels = 3 (RGB)
  AppendU32BE(Len, 2);        // height = 2
  AppendU32BE(Len, 4);        // width = 4
  AppendU16BE(Len, 8);        // depth = 8
  AppendU16BE(Len, 3);        // color mode = RGB
  AppendU32BE(Len, 0);        // ColorModeData len = 0
  // Image Resources section containing valid 8BIM $03ED (ResolutionInfo, 16 bytes)
  ResStart := 4 + 4 + 2 + 2 + 4 + 16; // 32 bytes (2-byte Pascal name padded to even = 2)
  AppendU32BE(Len, ResStart);
  AppendAscii(Len, '8BIM');
  AppendU16BE(Len, $03ED);    // PSD_RESN_INFO
  AppendU16BE(Len, 0);        // empty Pascal name (1 len byte + 1 pad byte)
  AppendU32BE(Len, 16);       // SizeOf(TResolutionInfo) = 16
  AppendU32BE(Len, 72 shl 16);// hRes 72.0
  AppendU16BE(Len, 1);        // hResUnit
  AppendU16BE(Len, 1);        // widthUnit
  AppendU32BE(Len, 72 shl 16);// vRes 72.0
  AppendU16BE(Len, 1);        // vResUnit
  AppendU16BE(Len, 1);        // heightUnit
  AppendU32BE(Len, 0);        // LayerAndMask len = 0
  AppendU16BE(Len, 0);        // Compression = raw
  Len := Len + 24;            // 3 * 2 * 4 pixel bytes
end;

procedure SeedTIFF(Variant: Integer; out Len: Integer);
var OffDesc, OffPix, OffBps, OffCmap, OffStrips, V: Integer;
begin
  FillChar(SeedBuf, 512, 0);
  Len := 0;
  if SeedVariant >= 0 then
    V := SeedVariant mod 4
  else
    V := Variant mod 4;
  case V of
    0: begin
      // Standard TIFF (42) with ImageDescription (tag 270) ASCII + RGB 4x2
      AppendAscii(Len, 'II'); AppendU16LE(Len, 42); AppendU32LE(Len, 8);
      AppendU16LE(Len, 10); // 10 tags
      OffBps := 8 + 2 + 10 * 12 + 4; // 134
      OffDesc := OffBps + 6;         // 140
      OffPix := OffDesc + 12;        // 152
      AppendTagLE(Len, 256, 4, 1, 4);        // ImageWidth = 4
      AppendTagLE(Len, 257, 4, 1, 2);        // ImageLength = 2
      AppendTagLE(Len, 258, 3, 3, OffBps);   // BitsPerSample = 8,8,8
      AppendTagLE(Len, 259, 3, 1, 1);        // Compression = none
      AppendTagLE(Len, 262, 3, 1, 2);        // Photometric = RGB
      AppendTagLE(Len, 270, 2, 8, OffDesc);  // ImageDescription (ASCII, 8 bytes)
      AppendTagLE(Len, 273, 4, 1, OffPix);   // StripOffsets
      AppendTagLE(Len, 277, 3, 1, 3);        // SamplesPerPixel = 3
      AppendTagLE(Len, 278, 4, 1, 2);        // RowsPerStrip = 2
      AppendTagLE(Len, 279, 4, 1, 24);       // StripByteCounts = 24
      AppendU32LE(Len, 0);                   // next IFD = 0
      AppendU16LE(Len, 8); AppendU16LE(Len, 8); AppendU16LE(Len, 8);
      AppendAscii(Len, 'hello!'#0#0#0#0#0#0);
      Len := OffPix + 24;
    end;
    1: begin
      // Valid BigTIFF (43) with StripOffsets & StripByteCounts as LONG[2]
      AppendAscii(Len, 'II'); AppendU16LE(Len, 43); AppendU16LE(Len, 8); AppendU16LE(Len, 0);
      AppendU64LE(Len, 16); // first IFD offset
      AppendU64LE(Len, 9);  // 9 tags
      OffBps := 16 + 8 + 9 * 20 + 8; // 212
      OffStrips := OffBps + 8;       // 220
      OffPix := OffStrips + 16;      // 236
      AppendBigTagLE(Len, 256, 4, 1, 4);            // Width = 4
      AppendBigTagLE(Len, 257, 4, 1, 2);            // Height = 2
      AppendBigTagLE(Len, 258, 3, 3, OffBps);       // BitsPerSample = 8,8,8
      AppendBigTagLE(Len, 259, 3, 1, 1);            // Compression = none
      AppendBigTagLE(Len, 262, 3, 1, 2);            // Photometric = RGB
      AppendBigTagLE(Len, 273, 4, 2, OffStrips);    // StripOffsets LONG[2]
      AppendBigTagLE(Len, 277, 3, 1, 3);            // SamplesPerPixel = 3
      AppendBigTagLE(Len, 278, 4, 1, 1);            // RowsPerStrip = 1
      AppendBigTagLE(Len, 279, 4, 2, OffStrips + 8);// StripByteCounts LONG[2]
      AppendU64LE(Len, 0);                          // next IFD = 0
      AppendU16LE(Len, 8); AppendU16LE(Len, 8); AppendU16LE(Len, 8); AppendU16LE(Len, 0);
      AppendU32LE(Len, OffPix); AppendU32LE(Len, OffPix + 12);
      AppendU32LE(Len, 12); AppendU32LE(Len, 12);
      Len := OffPix + 24;
    end;
    2: begin
      // Standard TIFF (42) with Compression=5 (LZW)
      AppendAscii(Len, 'II'); AppendU16LE(Len, 42); AppendU32LE(Len, 8);
      AppendU16LE(Len, 9);
      OffBps := 8 + 2 + 9 * 12 + 4; // 122
      OffPix := OffBps + 6;         // 128
      AppendTagLE(Len, 256, 4, 1, 4);
      AppendTagLE(Len, 257, 4, 1, 2);
      AppendTagLE(Len, 258, 3, 3, OffBps);
      AppendTagLE(Len, 259, 3, 1, 5);        // Compression = LZW
      AppendTagLE(Len, 262, 3, 1, 2);
      AppendTagLE(Len, 273, 4, 1, OffPix);
      AppendTagLE(Len, 277, 3, 1, 3);
      AppendTagLE(Len, 278, 4, 1, 2);        // RowsPerStrip = 2
      AppendTagLE(Len, 279, 4, 1, 16);
      AppendU32LE(Len, 0);
      AppendU16LE(Len, 8); AppendU16LE(Len, 8); AppendU16LE(Len, 8);
      // Simple LZW stream header (clear=256, some codes, EOI=257)
      AppendByte(Len, $80); AppendByte(Len, $00); AppendByte(Len, $40); AppendByte(Len, $80);
      Len := OffPix + 16;
    end;
  else
    begin
      // Standard TIFF (42) with SampleFormat=3 (IEEEFloat) + 32bpp + Palette + ColorMap
      AppendAscii(Len, 'II'); AppendU16LE(Len, 42); AppendU32LE(Len, 8);
      AppendU16LE(Len, 11);
      OffCmap := 8 + 2 + 11 * 12 + 4; // 146
      OffPix := OffCmap + 12;         // 158
      AppendTagLE(Len, 256, 4, 1, 1);        // Width = 1
      AppendTagLE(Len, 257, 4, 1, 1);        // Height = 1
      AppendTagLE(Len, 258, 3, 1, 32);       // BitsPerSample = 32
      AppendTagLE(Len, 259, 3, 1, 1);        // Compression = none
      AppendTagLE(Len, 262, 3, 1, 3);        // Photometric = Palette
      AppendTagLE(Len, 273, 4, 1, OffPix);   // StripOffsets
      AppendTagLE(Len, 277, 3, 1, 1);        // SamplesPerPixel = 1
      AppendTagLE(Len, 278, 4, 1, 1);        // RowsPerStrip = 1
      AppendTagLE(Len, 279, 4, 1, 4);        // StripByteCounts = 4
      AppendTagLE(Len, 320, 3, 3, OffCmap);  // ColorMap (3 words)
      AppendTagLE(Len, 339, 3, 1, 3);        // SampleFormat = IEEEFloat
      AppendU32LE(Len, 0);
      AppendU16LE(Len, 0); AppendU16LE(Len, 0); AppendU16LE(Len, 0);
      AppendU16LE(Len, 0); AppendU16LE(Len, 0); AppendU16LE(Len, 0);
      Len := OffPix + 4;
    end;
  end;
end;

procedure SeedForReader(Idx, Variant: Integer; out Len: Integer);
begin
  FillChar(SeedBuf, 256, 0);
  case Idx of
    0:  PutBytes(Len, [$42,$4D, $3A,0,0,0, 0,0,0,0, $36,0,0,0, $28,0,0,0, 4,0,0,0, 2,0,0,0, 1,0, 8,0, 1,0,0,0, 4,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0, 0,0,0,0, 0,0,0,0]);
    1:  PutBytes(Len, [$44,$44,$53,$20, $7C,0,0,0, 7,0,0,0, 2,0,0,0, 4,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0]);
    2:  PutStr(Len, 'GIF89a'#4#0#2#0#$80#0#0#0#0#0#$FF#$FF#$FF#$2C#0#0#0#0#4#0#2#0#0#2#2#$44#1#$3B);
    3:  PutStr(Len, '#?RADIANCE'#10'FORMAT=32-bit_rle_rgbe'#10#10'-Y 2 +X 4'#10#0#0#0#0#0#0#0#0);
    5:  PutBytes(Len, [0,0, 1,0, 1,0, 4,4,0,0, 1,0, 32,0, 40,0,0,0, 22,0,0,0, $28,0,0,0, 4,0,0,0, 8,0,0,0, 1,0, 32,0, 0,0,0,0, 0,0,0,0]);
    6:  PutBytes(Len, [$FF,$D8,$FF,$E0, 0,16, $4A,$46,$49,$46,0, 1,1,0, 0,1,0,1,0,0, $FF,$C0, 0,11, 8,0,2,0,4, 1,1,$11,0, $FF,$DA, 0,8, 1,1,0, 0,63,0, 0,$FF,$D9]);
    7:  SeedPCX(Len);
    8:  PutBytes(Len, [$89,$50,$4E,$47,$0D,$0A,$1A,$0A, 0,0,0,13, $49,$48,$44,$52, 0,0,0,4, 0,0,0,2, 8,2,0,0,0, 0,0,0,0]);
    9:  PutStr(Len, 'P6'#10'4 2'#10'255'#10'012345678901234567890123');
    10: SeedPSD(Len);
    11: PutStr(Len, 'qoif'#0#0#0#4#0#0#0#2#4#0#0#0#0#0#0#0#0#1);
    12: if (Variant mod 2 = 0) and (SeedVariant <> 1) then
          PutBytes(Len, [0,0,2, 0,0,0,0,0, 0,0,0,0, 4,0, 2,0, 24,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0])
        else
          PutBytes(Len, [0,0,2, 0,0,0,0,0, 0,0,0,0, 16,0, 1,0, 8,0, 0,0,0,0,0,0,0,0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]);
    13: SeedTIFF(Variant, Len);
    14: PutStr(Len, 'RIFF'#20#0#0#0'WEBPVP8L'#8#0#0#0#$2F#3#0#0#4#0#0#0);
    15: PutStr(Len, '/* XPM */'#10'static char *x[]={'#10'"4 2 1 1",'#10'". c #000000",'#10'"....",'#10'"...."};');
    16: PutBytes(Len, [0,0,0,108, 0,0,0,7, 0,0,0,2, 0,0,0,24, 0,0,0,4, 0,0,0,2, 0,0,0,0, 0,0,0,0, 0,0,0,24, 0,0,0,24, 0,0,0,0, 0,0,0,16]);
  else
    Len := 16;
  end;
  if Idx = 16 then Len := 128;
end;

procedure MutateAsciiToken(var Len: Integer);
const
  DecVals: array[0..11] of AnsiString = (
    '0', '1', '2', '4', '255', '4096', '65535', '1048576',
    '16777216', '2147483647', '4294967295', '4294967296'
  );
var
  Starts, Ends: array[0..31] of Integer;
  Count, I, Pick, OldLen, NewLen, Delta: Integer;
  Tok: AnsiString;
begin
  Count := 0;
  I := 0;
  while (I < Len) and (Count < Length(Starts)) do
  begin
    if (SeedBuf[I] >= Ord('0')) and (SeedBuf[I] <= Ord('9')) then
    begin
      Starts[Count] := I;
      while (I < Len) and (SeedBuf[I] >= Ord('0')) and (SeedBuf[I] <= Ord('9')) do Inc(I);
      Ends[Count] := I;
      Inc(Count);
    end else
      Inc(I);
  end;
  if Count = 0 then Exit;
  Pick := NextInt(Count);
  Tok := DecVals[NextInt(Length(DecVals))];
  OldLen := Ends[Pick] - Starts[Pick];
  NewLen := Length(Tok);
  Delta := NewLen - OldLen;
  if Len + Delta > 512 then Exit;
  if Delta <> 0 then
    Move(SeedBuf[Ends[Pick]], SeedBuf[Ends[Pick] + Delta], Len - Ends[Pick]);
  for I := 1 to NewLen do
    SeedBuf[Starts[Pick] + I - 1] := Byte(Tok[I]);
  Len := Len + Delta;
end;

procedure MutateDuplicateLine(var Len: Integer);
var
  Starts, Ends: array[0..31] of Integer;
  Count, I, LineStart, Pick, LineLen, InsPos: Integer;
begin
  Count := 0;
  LineStart := 0;
  for I := 0 to Len - 1 do
  begin
    if SeedBuf[I] = 10 then
    begin
      if (I > LineStart) and (Count < Length(Starts)) then
      begin
        Starts[Count] := LineStart;
        Ends[Count] := I + 1;
        Inc(Count);
      end;
      LineStart := I + 1;
    end;
  end;
  if Count = 0 then Exit;
  Pick := NextInt(Count);
  LineLen := Ends[Pick] - Starts[Pick];
  if (LineLen <= 0) or (Len + LineLen > 512) then Exit;
  InsPos := Ends[Pick];
  Move(SeedBuf[InsPos], SeedBuf[InsPos + LineLen], Len - InsPos);
  Move(SeedBuf[Starts[Pick]], SeedBuf[InsPos], LineLen);
  Len := Len + LineLen;
end;

procedure Mutate(var Len: Integer);
const
  IntVals: array[0..14] of LongWord = (
    0, 1, 2, 4, 8, 16, 255, 256, 1024, 4096, 8192, 16384, 32767, 32768, 65535
  );
var Ops, K, Pos, V: Integer;
    U: LongWord;
begin
  Ops := 1 + NextInt(4);
  for K := 1 to Ops do
  begin
    case NextInt(10) of
      0: if Len > 0 then SeedBuf[NextInt(Len)] := Byte(NextInt(256));
      1: if Len > 4 then
         begin
           Pos := NextInt(Len);
           case NextInt(7) of
             0: V := 0; 1: V := 1; 2: V := 8; 3: V := $FF; 4: V := $7F; 5: V := $80; else V := $FE;
           end;
           SeedBuf[Pos] := Byte(V);
         end;
      2: if Len > 8 then
         begin
           Pos := NextInt(Len - 3);
           SeedBuf[Pos] := $FF; SeedBuf[Pos+1] := $FF; SeedBuf[Pos+2] := $FF; SeedBuf[Pos+3] := $FF;
         end;
      3: if Len < 512 then
         begin
           V := 1 + NextInt(16);
           while (V > 0) and (Len < 512) do
           begin
             SeedBuf[Len] := Byte(NextInt(256)); Inc(Len); Dec(V);
           end;
         end;
      4: if Len > 8 then Len := Len - 1 - NextInt(Len div 4 + 1);
      5: if Len > 4 then
         begin
           Pos := NextInt(Len - 1);
           SeedBuf[Pos] := Byte($FF); SeedBuf[Pos+1] := Byte($FF);
         end;
      6: if Len > 8 then
         begin
           // Small interesting integers (1..64) for lengths/counts/offsets
           Pos := NextInt(Len);
           SeedBuf[Pos] := Byte(1 + NextInt(64));
         end;
      7: if Len > 8 then
         begin
           // Generic 16-bit / 32-bit boundary values (LE or BE) for dimensions/counts
           U := IntVals[NextInt(Length(IntVals))];
           if NextInt(2) = 0 then
           begin
             Pos := NextInt(Len - 1);
             if NextInt(2) = 0 then
             begin
               SeedBuf[Pos] := Byte(U and $FF);
               SeedBuf[Pos+1] := Byte((U shr 8) and $FF);
             end else
             begin
               SeedBuf[Pos] := Byte((U shr 8) and $FF);
               SeedBuf[Pos+1] := Byte(U and $FF);
             end;
           end else
           begin
             Pos := NextInt(Len - 3);
             if NextInt(2) = 0 then
             begin
               SeedBuf[Pos] := Byte(U and $FF);
               SeedBuf[Pos+1] := Byte((U shr 8) and $FF);
               SeedBuf[Pos+2] := Byte((U shr 16) and $FF);
               SeedBuf[Pos+3] := Byte((U shr 24) and $FF);
             end else
             begin
               SeedBuf[Pos] := Byte((U shr 24) and $FF);
               SeedBuf[Pos+1] := Byte((U shr 16) and $FF);
               SeedBuf[Pos+2] := Byte((U shr 8) and $FF);
               SeedBuf[Pos+3] := Byte(U and $FF);
             end;
           end;
         end;
      8: MutateAsciiToken(Len);
      9: MutateDuplicateLine(Len);
    end;
  end;
  if Len < 0 then Len := 0;
  if Len > 512 then Len := 512;
end;

function IsStringExtraKey(const K: string): Boolean;
begin
  Result :=
    (K = 'TiffImageDescription') or (K = 'TiffArtist') or (K = 'TiffCopyright') or
    (K = 'TiffSoftware') or (K = 'TiffMake') or (K = 'TiffModel') or
    (K = 'TiffDateTime') or (K = 'TiffDocumentName');
end;

procedure SaveHit(const OutDir, Tag: string; Len: Integer);
var
  FS: TFileStream;
  SavePath: string;
begin
  SavePath := IncludeTrailingPathDelimiter(OutDir) + Tag + '_' + IntToStr(CurIter) + '.bin';
  FS := TFileStream.Create(SavePath, fmCreate);
  try
    if Len > 0 then FS.WriteBuffer(SeedBuf[0], Len);
  finally
    FS.Free;
  end;
end;

procedure CheckOracles(Img: TFPMemoryImage; const RName, OutDir: string; Len: Integer; ElapsedMs: QWord; Seen: TStringList; var OracleHits: Integer);
var
  K: Integer;
  Key, Val, Sig: string;
begin
  // Oracle 1: Metadata info-leak (string tag longer than the entire input buffer)
  for K := 0 to Img.ExtraCount - 1 do
  begin
    Key := Img.ExtraKey[K];
    Val := Img.ExtraValue[K];
    if IsStringExtraKey(Key) and (Length(Val) > Len) then
    begin
      Sig := RName + ':ORACLE_INFO_LEAK:' + Key;
      if Seen.IndexOf(Sig) < 0 then
      begin
        Seen.Add(Sig);
        Inc(OracleHits);
        SaveHit(OutDir, RName + '_ORACLE_INFO_LEAK_' + Key, Len);
        WriteLn(StdErr, '!!! ORACLE [', Sig, '] iter=', CurIter, ' input_len=', Len, ' extra_len=', Length(Val));
        Flush(StdErr);
      end;
    end;
  end;
  // Oracle 2: Latency DoS (tiny <=4KB input takes >150 ms)
  if ElapsedMs > 150 then
  begin
    Sig := RName + ':ORACLE_SLOW';
    if Seen.IndexOf(Sig) < 0 then
    begin
      Seen.Add(Sig);
      Inc(OracleHits);
      SaveHit(OutDir, RName + '_ORACLE_SLOW_' + IntToStr(ElapsedMs) + 'ms', Len);
      WriteLn(StdErr, '!!! ORACLE [', Sig, '] iter=', CurIter, ' input_len=', Len, ' ms=', ElapsedMs);
      Flush(StdErr);
    end;
  end;
end;

var
  TargetIdx, Iters, Len: Integer;
  R: TFPCustomImageReader;
  RName, OutDir, Sig: string;
  Img: TFPMemoryImage;
  MS: TMemoryStream;
  ExcTotal, BugHits, OracleHits: Integer;
  T0, Dt: QWord;
  Seen: TStringList;
begin
  TargetIdx := StrToIntDef(ParamStr(1), -1);
  Iters := StrToIntDef(ParamStr(2), 5000);
  OutDir := ParamStr(3);
  if OutDir = '' then OutDir := '/home/pivlinux/hunt_lab/hits';
  ForceDirectories(OutDir);
  {$PUSH}{$Q-}{$R-}RngState := UInt64(StrToInt64Def(ParamStr(4), 1337)) * 2685821657736338717 + 1;{$POP}
  SeedVariant := StrToIntDef(ParamStr(5), -1);

  Seen := TStringList.Create;
  Seen.Sorted := True;
  Seen.Duplicates := dupIgnore;
  ExcTotal := 0; BugHits := 0; OracleHits := 0;
  MakeReader(TargetIdx, R, RName);
  if R = nil then Halt(2);
  try
    for CurIter := 1 to Iters do
    begin
      SeedForReader(TargetIdx, CurIter, Len);
      if CurIter > 4 then Mutate(Len);
      if (CurIter > 4) and (CurIter mod 3 = 0) then Mutate(Len);
      MS := TMemoryStream.Create;
      Img := TFPMemoryImage.Create(0, 0);
      try
        if Len > 0 then MS.WriteBuffer(SeedBuf[0], Len);
        MS.Position := 0;
        T0 := GetTickCount64;
        try
          Img.LoadFromStream(MS, R);
          Dt := GetTickCount64 - T0;
          CheckOracles(Img, RName, OutDir, Len, Dt, Seen, OracleHits);
        except
          on E: FPImageException do
          begin
            Inc(ExcTotal);
            Dt := GetTickCount64 - T0;
            if Dt > 150 then
              CheckOracles(Img, RName, OutDir, Len, Dt, Seen, OracleHits);
          end;
          on E: EReadError do Inc(ExcTotal);
          on E: EStreamError do Inc(ExcTotal);
          on E: Exception do
          begin
            Sig := RName + ':' + E.ClassName + ':' + Copy(E.Message, 1, 80);
            if Seen.IndexOf(Sig) < 0 then
            begin
              Seen.Add(Sig);
              Inc(BugHits);
              SaveHit(OutDir, RName + '_' + E.ClassName, Len);
              WriteLn(StdErr, '!!! HIT [', Sig, '] iter=', CurIter, ' len=', Len);
              DumpExceptionBackTrace(StdErr);
              Flush(StdErr);
            end;
          end;
        end;
      finally
        Img.Free; MS.Free;
      end;
      if CurIter mod 500 = 0 then
      begin
        R.Free; MakeReader(TargetIdx, R, RName);
      end;
    end;
  finally
    R.Free; Seen.Free;
  end;
  WriteLn(StdErr, '[DONE] ', RName, ' iters=', Iters, ' expected_exc=', ExcTotal, ' bug_hits=', BugHits, ' oracle_hits=', OracleHits);
end.
