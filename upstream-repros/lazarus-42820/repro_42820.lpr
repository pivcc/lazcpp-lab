program repro_42820;
{$mode objfpc}{$H+}
uses
  Classes, SysUtils, LResources;

var
  Src, Dst: TStringStream;
  Mode, Txt: string;
begin
  Mode := '';
  if ParamCount >= 1 then Mode := ParamStr(1);

  if Mode = 'end_in_list' then
    Txt := 'object SeedF: TForm' + LineEnding +
           '  Width = #00' + LineEnding +
           '  object B1: TButton' + LineEnding +
           '    Caption =(''hi''' + LineEnding +
           ' (end' + LineEnding +
           'end' + LineEnding
  else if Mode = 'object_end' then
    Txt := 'object end' + LineEnding
  else if Mode = 'object_end_nested' then
    Txt := 'object F: TForm' + LineEnding +
           '  object end' + LineEnding +
           'end' + LineEnding
  else if Mode = 'dot_end_in_list' then
    Txt := 'object F: TForm' + LineEnding +
           '  Caption = (.end)' + LineEnding +
           'end' + LineEnding
  else
  begin
    Writeln('Usage: repro_42820 end_in_list|object_end|object_end_nested|dot_end_in_list');
    Halt(2);
  end;

  Src := TStringStream.Create(Txt);
  Dst := TStringStream.Create('');
  try
    try
      LRSObjectTextToBinary(Src, Dst);
      Writeln(Mode, ': FINISHED');
    except
      on E: Exception do
        Writeln(Mode, ': EXCEPTION ', E.ClassName, ': ', E.Message);
    end;
  finally
    Dst.Free;
    Src.Free;
  end;
end.
