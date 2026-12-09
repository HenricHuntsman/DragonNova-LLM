# Windows PowerShell 5.1+; local Ollama only. No downloads or file writes.
[CmdletBinding()]
param(
    [string[]]$Model = @(),
    [ValidateRange(1, 1024)][int]$Tokens = 64,
    [ValidateRange(1, 10)][int]$Runs = 3
)
$ErrorActionPreference = 'Stop'
$base = 'http://127.0.0.1:11434'
try {
    $installed = @( (Invoke-RestMethod -Uri "$base/api/tags" -TimeoutSec 10).models )
} catch {
    throw "Local Ollama is unavailable. Start Ollama and retry. $($_.Exception.Message)"
}
$installed | Select-Object name, size, digest | Format-Table -AutoSize | Out-Host
if ($Model.Count -eq 0) { return }
foreach ($name in $Model) {
    if ($name -cnotin @($installed.name)) {
        throw "Model '$name' is not installed. Use the exact name shown above; no model is downloaded automatically."
    }
}
$prompt = 'Explain binary search in three short sentences.'
$results = foreach ($name in $Model) {
    for ($i = 1; $i -le $Runs; $i++) {
        $payload = @{
            model = $name
            prompt = $prompt
            stream = $false
            keep_alive = 0
            options = @{ num_predict = $Tokens; temperature = 0; seed = 42; num_ctx = 2048 }
        } | ConvertTo-Json -Depth 5
        $r = Invoke-RestMethod -Uri "$base/api/generate" -Method Post -ContentType 'application/json' -Body $payload -TimeoutSec 600
        if (-not $r.done) { throw "Incomplete response from $name" }
        $rate = $null
        if ($r.eval_duration -gt 0) {
            $rate = [math]::Round($r.eval_count * 1e9 / $r.eval_duration, 2)
        }
        [pscustomobject]@{
            timestamp_utc = [DateTime]::UtcNow.ToString('o')
            model = $name
            digest = ($installed | Where-Object { $_.name -ceq $name } | Select-Object -First 1).digest
            run = $i
            requested_tokens = $Tokens
            generated_tokens = $r.eval_count
            decode_tokens_per_second = $rate
            load_seconds = [math]::Round($r.load_duration / 1e9, 3)
            total_seconds = [math]::Round($r.total_duration / 1e9, 3)
            done_reason = $r.done_reason
        }
    }
}
$results
