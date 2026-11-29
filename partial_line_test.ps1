# partial_line_test.ps1 - test R9 (a line that arrives in two parts) on Windows.
# 1. Start chat_server 6000 and at least one chat_client.
# 2. Run this script in PowerShell:  .\partial_line_test.ps1
# The other client shows "userN joined", then nothing for 2 seconds, then "userN: Hello".
$c = New-Object System.Net.Sockets.TcpClient("127.0.0.1", 6000)
$s = $c.GetStream()
$b = [Text.Encoding]::ASCII.GetBytes("Hel"); $s.Write($b, 0, $b.Length); $s.Flush()
Start-Sleep 2
$b = [Text.Encoding]::ASCII.GetBytes("lo`n"); $s.Write($b, 0, $b.Length); $s.Flush()
Start-Sleep 1
$c.Close()
