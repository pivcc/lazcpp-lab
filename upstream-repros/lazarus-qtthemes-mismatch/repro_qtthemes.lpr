program repro_qtthemes;
{$mode objfpc}{$H+}
uses
  Interfaces, Forms, Controls, Graphics, Themes, Types, Classes, SysUtils;

var
  F: TForm;
  D: TThemedElementDetails;
begin
  Application.Initialize;
  F := TForm.CreateNew(nil);
  try
    F.SetBounds(20, 20, 200, 120);
    F.Show;
    Application.ProcessMessages;
    D := ThemeServices.GetElementDetails(trGripper);
    ThemeServices.DrawElement(F.Canvas.Handle, D, Rect(0, 0, 20, 100));
    Writeln('QTTHEMES_DRAW_DONE');
    Flush(Output);
  finally
    F.Free;
  end;
end.
