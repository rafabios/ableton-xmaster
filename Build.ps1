param([ValidateSet('Debug','Release')][string]$Configuration='Release',[string]$JuceSource='')
$ErrorActionPreference='Stop'
$cmd=Get-Command cmake -ErrorAction SilentlyContinue
$cmake=if($cmd){$cmd.Source}else{& "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.CMake.Project -find 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe' | Select-Object -First 1}
if(-not $cmake){throw 'CMake / Visual Studio Build Tools nao encontrado'}
$a=@('-S',$PSScriptRoot,'-B',"$PSScriptRoot/build",'-A','x64')
if($JuceSource){$a+="-DFETCHCONTENT_SOURCE_DIR_JUCE=$JuceSource"}
& $cmake @a; if($LASTEXITCODE){throw 'Falha ao configurar'}
# A etiqueta de versao do Windows so muda se este arquivo for refeito.
Get-ChildItem "$PSScriptRoot/build" -Recurse -Filter '*_resources.rc' -ErrorAction SilentlyContinue | Remove-Item
& $cmake --build "$PSScriptRoot/build" --config $Configuration --parallel 4; if($LASTEXITCODE){throw 'Falha ao compilar'}
& (Join-Path (Split-Path $cmake) 'ctest.exe') --test-dir "$PSScriptRoot/build" -C $Configuration --output-on-failure; if($LASTEXITCODE){throw 'Falha nos testes'}
