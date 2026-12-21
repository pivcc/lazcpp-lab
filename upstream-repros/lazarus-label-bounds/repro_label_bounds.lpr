program repro_label_bounds;
{$mode objfpc}{$H+}
uses
  Interfaces, Forms, Controls, StdCtrls, Classes, SysUtils;

var
  F: TForm;
  L: TLabel;
begin
  Application.Initialize;
  Application.CaptureExceptions := False;
  F := TForm.CreateNew(nil);
  try
    F.SetBounds(20, 20, 480, 320);
    L := TLabel.Create(F);
    L.Parent := F;
    L.Font.Size := 50;
    L.Caption := StringOfChar('A', 4096);
    F.Show;
    Application.ProcessMessages;
    Writeln('LABEL_AUTOSIZE_SURVIVED W=', L.Width, ' H=', L.Height);
    Flush(Output);
  finally
    F.Free;
  end;
end.
