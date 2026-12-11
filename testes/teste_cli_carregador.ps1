# Fase 5 - Testes ponta a ponta do Carregador via terminal (Yago).
# Cobre os cenarios 3-6 e 9-10 da Secao 8 pela CLI e a regressao 13 (Fases 1-4).
# Uso: powershell -NoProfile -ExecutionPolicy Bypass -File testes/teste_cli_carregador.ps1 [-SemRegressao]
param([switch]$SemRegressao)
$ErrorActionPreference = 'Stop'
$raiz = Split-Path $PSScriptRoot -Parent
$pasta = Join-Path ([IO.Path]::GetTempPath()) ('sicxe-carregador-' + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $pasta | Out-Null
$script:checks = 0
$script:saida = ''

function Verificar([bool]$ok, [string]$mensagem) {
    if (!$ok) { throw "FALHOU: $mensagem" }
    $script:checks++
}

# Roda um executavel da raiz dentro da pasta temporaria e confere o codigo de saida.
function Rodar([string]$exe, [string[]]$argumentos, [int]$esperado) {
    $out = Join-Path $pasta 'stdout.txt'; $err = Join-Path $pasta 'stderr.txt'
    $opcoes = @{ FilePath=(Join-Path $raiz $exe); Wait=$true; PassThru=$true; WindowStyle='Hidden';
        WorkingDirectory=$pasta; RedirectStandardOutput=$out; RedirectStandardError=$err }
    if ($argumentos.Count) { $opcoes.ArgumentList=($argumentos | ForEach-Object { '"' + $_ + '"' }) -join ' ' }
    try { $p = Start-Process @opcoes }
    catch { throw "Nao foi possivel executar ${exe}: $($_.Exception.Message)" }
    $script:saida = (Get-Content -LiteralPath $out -Raw) + (Get-Content -LiteralPath $err -Raw)
    Verificar ($p.ExitCode -eq $esperado) "$exe $($argumentos -join ' ') retornou $($p.ExitCode), esperado $esperado"
}

# Montagem relocavel em pasta propria (o montador gera MASMAPRG.ASM no diretorio de trabalho).
function Montar-Rel([string]$fonte, [string]$destino) {
    $masm = Join-Path $pasta 'MASMAPRG.ASM'
    if (Test-Path -LiteralPath $masm) { Remove-Item -LiteralPath $masm }
    Rodar 'montador.exe' @('--relocavel', (Join-Path $raiz $fonte), $destino) 0
}

try {
    $simples = Join-Path $pasta 'relocavel_simples.rel'
    $principal = Join-Path $pasta 'principal.rel'
    $rotina = Join-Path $pasta 'rotina.rel'
    $ligadoRel = Join-Path $pasta 'ligado.rel'
    $ligadoRbm = Join-Path $pasta 'ligado.rbm'
    $ligadoObj = Join-Path $pasta 'ligado.obj'
    Montar-Rel 'exemplos/carregamento/relocavel_simples.asm' $simples
    Montar-Rel 'exemplos/ligacao/principal.asm' $principal
    Montar-Rel 'exemplos/ligacao/rotina.asm' $rotina

    # Cenario 3: o mesmo .rel em tres bases, mesmo A.
    foreach ($base in @('0000', '0200', '0500')) {
        Rodar 'carregador.exe' @('--carga', $base, '--detalhado', $simples) 0
        Verificar ($script:saida -match 'RELSIM' -and $script:saida -match $base) "carregador.exe mostra segmento RELSIM em $base"
        Rodar 'simulador.exe' @('--carga', $base, $simples) 0
        Verificar ($script:saida -match 'A=000008') "relocavel_simples em $base termina com A=000008"
    }

    # Cenario 1/2 pela CLI: objetos absolutos continuam funcionando.
    Rodar 'carregador.exe' @((Join-Path $raiz 'exemplos/soma.obj')) 0
    Rodar 'simulador.exe' @((Join-Path $raiz 'exemplos/soma.obj')) 0
    Verificar ($script:saida -match 'A=000008') 'soma.obj continua com A=000008'

    # Fluxo (a): Ligador-Relocador -> Carregador Absoluto.
    Rodar 'ligador.exe' @('0300', $ligadoObj, $principal, $rotina) 0
    Rodar 'simulador.exe' @($ligadoObj) 0
    Verificar ($script:saida -match 'A=000008') 'fluxo (a) termina com A=000008'

    # Cenario 4 / fluxo (b): ligador --relocavel -> Carregador Relocador em 0100 e 0600.
    Rodar 'ligador.exe' @('--relocavel', $ligadoRel, $principal, $rotina) 0
    Verificar ((Get-Content -LiteralPath $ligadoRel -First 1) -eq 'SICXE-REL-1') 'saida --relocavel no formato SICXE-REL-1'
    foreach ($base in @('0100', '0600')) {
        Rodar 'simulador.exe' @('--carga', $base, $ligadoRel) 0
        Verificar ($script:saida -match 'A=000008') "ligado.rel em $base termina com A=000008"
    }
    Rodar 'simulador.exe' @('--carga', '0300', $ligadoRel) 0
    $finalRel = ($script:saida.Trim() -split "`n")[-1]

    # Cenario 5: --mapa-bits (SICXE-RBM-1) em 0300 da o mesmo resultado que os registros M.
    Rodar 'ligador.exe' @('--mapa-bits', $ligadoRbm, $principal, $rotina) 0
    Verificar ((Get-Content -LiteralPath $ligadoRbm -First 1) -eq 'SICXE-RBM-1') 'saida --mapa-bits no formato SICXE-RBM-1'
    Verificar (@((Get-Content -LiteralPath $ligadoRbm) -match '^B\^').Count -gt 0) 'objeto RBM tem registros B'
    Rodar 'carregador.exe' @('--carga', '0300', '--mapa', $ligadoRel) 0
    $mapaRel = $script:saida -split "`n" | Where-Object { $_ -match '^\s*0{0,2}[0-9A-F]{4}:?\s+([0-9A-F]{2}\s?)+' }
    Rodar 'carregador.exe' @('--carga', '0300', '--mapa', $ligadoRbm) 0
    $mapaRbm = $script:saida -split "`n" | Where-Object { $_ -match '^\s*0{0,2}[0-9A-F]{4}:?\s+([0-9A-F]{2}\s?)+' }
    Verificar (($mapaRel -join "`n") -eq ($mapaRbm -join "`n")) 'mapa de memoria RBM identico ao de registros M'
    Rodar 'simulador.exe' @('--carga', '0300', $ligadoRbm) 0
    Verificar (($script:saida.Trim() -split "`n")[-1] -eq $finalRel) 'execucao RBM identica a de registros M'

    # Cenario 6 / fluxo (c): Carregador Ligador direto na memoria, sem .obj intermediario.
    $antes = @(Get-ChildItem -LiteralPath $pasta -Filter '*.obj').Count
    Rodar 'carregador.exe' @('--carga', '0400', '--detalhado', $principal, $rotina) 0
    Verificar ($script:saida -match 'MAIN' -and $script:saida -match 'SUBMOD') 'carregador.exe lista os dois segmentos'
    Rodar 'simulador.exe' @('--carga', '0400', $principal, $rotina) 0
    Verificar ($script:saida -match 'A=000008') 'Carregador Ligador termina com A=000008'
    Verificar (@(Get-ChildItem -LiteralPath $pasta -Filter '*.obj').Count -eq $antes) 'nenhum .obj intermediario criado'

    # Cenarios 9 e 10: erros com codigo 1 e mensagem.
    Rodar 'carregador.exe' @('--carga', '0FF0', $simples) 1
    Verificar ($script:saida.Trim().Length -gt 0) 'estouro de 4096 bytes explicado'
    Rodar 'carregador.exe' @($principal) 1
    Verificar ($script:saida -match 'ROTINA') 'externo pendente apontado'
    Rodar 'carregador.exe' @((Join-Path $raiz 'testes/objeto_invalido.obj')) 1
    Verificar ($script:saida -match 'linha') 'objeto corrompido informa a linha'
    Rodar 'carregador.exe' @('--carga', 'XYZ', $simples) 2

    # Retrocompatibilidade do ligador: modo antigo continua passando.
    $cliLigador = Join-Path $raiz 'testes/teste_cli_ligador.ps1'
    & powershell -NoProfile -ExecutionPolicy Bypass -File $cliLigador | Out-Null
    Verificar ($LASTEXITCODE -eq 0) 'teste_cli_ligador.ps1 continua passando'

    # Cenario 13: regressao das baterias das Fases 1-4 (executaveis ja compilados).
    if (!$SemRegressao) {
        $baterias = @('teste_sim_real', 'teste_integracao', 'teste_instrucoes', 'teste_montador', 'teste_programa',
            'teste_macros_parser', 'teste_macros_tabela', 'teste_expansao', 'teste_macros', 'teste_interface_macros', 'teste_ligador')
        Push-Location $raiz
        try {
            foreach ($b in $baterias) {
                $exe = Join-Path $raiz "$b.exe"
                Verificar (Test-Path -LiteralPath $exe) "$b.exe compilado (rode compilar.ps1 antes)"
                if ($b -eq 'teste_sim_real') { & $exe 'exemplo.obj' | Out-Null } else { & $exe | Out-Null }
                Verificar ($LASTEXITCODE -eq 0) "$b passou"
            }
            & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $raiz 'testes/teste_cli.ps1') | Out-Null
            Verificar ($LASTEXITCODE -eq 0) 'teste_cli.ps1 passou'
        } finally { Pop-Location }
    }
    Write-Output "CLI carregador: $script:checks verificacoes passaram."
} finally {
    Get-ChildItem -LiteralPath $pasta -File | Remove-Item
    Remove-Item -LiteralPath $pasta
}
