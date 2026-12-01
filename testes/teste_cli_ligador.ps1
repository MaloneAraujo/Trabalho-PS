$ErrorActionPreference = 'Stop'
$raizLigacao = Split-Path $PSScriptRoot -Parent
$pastaLigacao = Join-Path ([IO.Path]::GetTempPath()) ('sicxe-ligador-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $pastaLigacao | Out-Null
$script:checksLigacao = 0
function Verificar-Ligacao([bool]$ok, [string]$mensagem) {
    if (!$ok) { throw "FALHOU: $mensagem" }
    $script:checksLigacao++
}
function Rodar-Ligacao([string]$exe, [string[]]$argumentos, [int]$esperado) {
    $opcoes = @{ FilePath=(Join-Path $raizLigacao $exe); Wait=$true; PassThru=$true; WindowStyle='Hidden';
        WorkingDirectory=$pastaLigacao;
        RedirectStandardOutput=(Join-Path $pastaLigacao 'stdout.txt');
        RedirectStandardError=(Join-Path $pastaLigacao 'stderr.txt') }
    if ($argumentos.Count) { $opcoes.ArgumentList=($argumentos | ForEach-Object { '"' + $_ + '"' }) -join ' ' }
    try { $p = Start-Process @opcoes }
    catch { throw "Nao foi possivel executar ${exe}: $($_.Exception.Message)" }
    Verificar-Ligacao ($p.ExitCode -eq $esperado) "$exe retornou $esperado"
}
try {
    $a = Join-Path $pastaLigacao 'principal.rel'
    $b = Join-Path $pastaLigacao 'rotina.rel'
    $obj = Join-Path $pastaLigacao 'ligado.obj'
    $erroObj = Join-Path $pastaLigacao 'erro.obj'
    Rodar-Ligacao 'montador.exe' @('--relocavel',(Join-Path $raizLigacao 'exemplos/ligacao/principal.asm'),$a) 0
    Rodar-Ligacao 'montador.exe' @('--relocavel',(Join-Path $raizLigacao 'exemplos/ligacao/rotina.asm'),$b) 0
    Verificar-Ligacao ((Get-Content -LiteralPath $a -First 1) -eq 'SICXE-REL-1') 'formato versionado'
    Rodar-Ligacao 'ligador.exe' @('--detalhado','0300',$obj,$a,$b) 0
    $saidaLig = Get-Content (Join-Path $pastaLigacao 'stdout.txt') -Raw
    Verificar-Ligacao ($saidaLig -match 'Passagem 1 - Tabela de Simbolos Globais' -and $saidaLig -match 'Passagem 2 - Campos relocados') 'saida detalhada exibe passagens e TSG'
    Verificar-Ligacao ((Get-Content -LiteralPath $obj -First 1) -eq 'HMAIN  000300000030') 'registro H preserva nome do modulo principal'
    Rodar-Ligacao 'simulador.exe' @($obj) 0
    Verificar-Ligacao ((Get-Content (Join-Path $pastaLigacao 'stdout.txt') -Raw) -match 'A=000008') 'programa ligado executa'
    $hashObj = (Get-FileHash -LiteralPath $obj).Hash
    Rodar-Ligacao 'ligador.exe' @('0300',$obj,$a,$b) 1
    Verificar-Ligacao ((Get-FileHash -LiteralPath $obj).Hash -eq $hashObj) 'saida anterior preservada'
    $hashEntrada = (Get-FileHash -LiteralPath $a).Hash
    Rodar-Ligacao 'ligador.exe' @('0300',$a,$a,$b) 1
    Verificar-Ligacao ((Get-FileHash -LiteralPath $a).Hash -eq $hashEntrada) 'entrada nunca sobrescrita'
    Rodar-Ligacao 'ligador.exe' @('0300',$erroObj,$a) 1
    Verificar-Ligacao (!(Test-Path -LiteralPath $erroObj)) 'erro de simbolo nao publica objeto'
    Rodar-Ligacao 'ligador.exe' @('0FFF',$erroObj,$a,$b) 1
    Rodar-Ligacao 'ligador.exe' @('XYZ',$erroObj,$a,$b) 2
    Rodar-Ligacao 'simulador.exe' @($a) 1
    Write-Output "CLI ligador: $script:checksLigacao verificacoes passaram."
} finally {
    foreach ($nome in @('principal.rel','rotina.rel','ligado.obj','erro.obj','stdout.txt','stderr.txt','MASMAPRG.ASM','MASMAPRG.ASM.tmp')) {
        $arquivo = Join-Path $pastaLigacao $nome
        if (Test-Path -LiteralPath $arquivo) { Remove-Item -LiteralPath $arquivo }
    }
    Remove-Item -LiteralPath $pastaLigacao
}
