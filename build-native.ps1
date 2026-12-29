#Requires -Version 7.0
param(
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$BuildTools = '35.0.0',
    [string]$Ndk, [string]$Tools, [string]$PlatformResources, [string]$DemoKey
)
$ErrorActionPreference='Stop'
if (!$Sdk){$Sdk=$env:ANDROID_SDK_ROOT}
if (!$Sdk){$Sdk=Join-Path $env:LOCALAPPDATA 'Android\Sdk'}
if (!$Ndk){$Ndk=Join-Path $Sdk 'ndk\27.2.12479018'}
if (!$Tools){$Tools=Join-Path $Sdk "build-tools\$BuildTools"}
if (!$PlatformResources){$PlatformResources=Join-Path $Sdk 'platforms\android-35\android.jar'}
$tc=Join-Path $Ndk 'toolchains\llvm\prebuilt\windows-x86_64\bin'
$glue=Join-Path $Ndk 'sources\android\native_app_glue'
$main=Join-Path $PSScriptRoot 'app\src\main'
$cpp="$main\cpp";$ig="$cpp\imgui";$out="$PSScriptRoot\build-native"
foreach($file in @("$tc\clang++.exe","$glue\android_native_app_glue.c","$Tools\aapt2.exe","$Tools\zipalign.exe","$Tools\lib\apksigner.jar",$PlatformResources)){
    if(!(Test-Path -LiteralPath $file)){throw "Cannot find $file"}
}
foreach($command in @('java','keytool')){Get-Command $command -ErrorAction Stop | Out-Null}
function Assert-Step($what){if($LASTEXITCODE -ne 0){throw "$what failed ($LASTEXITCODE)"}}
$targets=[ordered]@{'arm64-v8a'='aarch64-linux-android26';'x86_64'='x86_64-linux-android26'}
$cppFiles=@("$cpp/main.cpp","$cpp/starflow.cpp","$ig/imgui.cpp","$ig/imgui_tables.cpp","$ig/imgui_widgets.cpp","$ig/imgui_draw.cpp","$ig/backends/imgui_impl_android.cpp","$ig/backends/imgui_impl_opengl3.cpp")
foreach($abi in $targets.Keys){
    Write-Host "Building $abi"
    $lib="$out/lib/$abi";New-Item -ItemType Directory -Force -Path $lib | Out-Null
    $common=@("--target=$($targets[$abi])","-I$ig","-I$ig/backends","-I$glue","-fPIC","-O2","-ffunction-sections","-fdata-sections","-DNDEBUG","-DIMGUI_IMPL_OPENGL_ES3")
    & "$tc/clang.exe" @common -c "$glue/android_native_app_glue.c" -o "$out/glue-$abi.o"
    Assert-Step 'Glue'
    & "$tc/clang++.exe" @common -std=c++17 -shared -static-libstdc++ @cppFiles "$out/glue-$abi.o" -u ANativeActivity_onCreate '-Wl,-soname,libstarflow.so' '-Wl,--gc-sections,--no-undefined,-z,max-page-size=16384' -landroid -llog -lEGL -lGLESv3 -o "$lib/libstarflow.so"
    Assert-Step "Native compile for $abi"
    & "$tc/llvm-strip.exe" --strip-unneeded "$lib/libstarflow.so"
    Assert-Step 'Strip'
}
[xml]$manifest=Get-Content "$main/AndroidManifest.xml" -Raw -Encoding utf8
$manifest.DocumentElement.SetAttribute('package','studio.starflow.panel')
$manifest.Save("$out/AndroidManifest.xml")
# Some Windows AAPT2 builds fail to enumerate absolute directories
# across drives. Keep tool paths absolute but resource operands relative.
$aapt=(Resolve-Path -LiteralPath "$Tools\aapt2.exe").Path
$platform=(Resolve-Path -LiteralPath $PlatformResources).Path
Push-Location -LiteralPath $PSScriptRoot
try {
    & $aapt compile --dir 'app\src\main\res' -o 'build-native\compiled.zip'
    Assert-Step 'Compile resources'
    & $aapt link -I $platform --manifest 'build-native\AndroidManifest.xml' --min-sdk-version 26 --target-sdk-version 35 --version-code 9 --version-name 9.0 -A 'app\src\main\assets' -o 'build-native\unsigned.apk' 'build-native\compiled.zip'
    Assert-Step 'Link resources'
} finally { Pop-Location }
$zip=[System.IO.Compression.ZipFile]::Open("$out/unsigned.apk",[System.IO.Compression.ZipArchiveMode]::Update)
try{
    foreach($abi in $targets.Keys){
        $entry="lib/$abi/libstarflow.so"
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$out/$entry",$entry,[IO.Compression.CompressionLevel]::Optimal) | Out-Null
    }
}finally{$zip.Dispose()}
& "$Tools/zipalign.exe" -p -f 4 "$out/unsigned.apk" "$out/aligned.apk"
Assert-Step 'Align'
$key="$out/debug.p12"
if($DemoKey){
    if(!(Test-Path -LiteralPath $DemoKey -PathType Leaf)){throw "Missing local demo keystore"}
    $key=(Resolve-Path -LiteralPath $DemoKey).Path
}
if(!(Test-Path -LiteralPath $key)){
    & keytool -genkeypair -keystore $key -alias demo -storepass android -keypass android -dname 'CN=Android Debug, O=Android, C=US' -keyalg RSA -keysize 2048 -validity 3650 -noprompt
    Assert-Step 'Create local debug keystore'
}
& java -jar "$Tools/lib/apksigner.jar" sign --ks $key --ks-key-alias demo --ks-pass pass:android --key-pass pass:android --v4-signing-enabled false --out "$out/Starflow.apk" "$out/aligned.apk"
Assert-Step 'Sign'
& java -jar "$Tools/lib/apksigner.jar" verify --verbose "$out/Starflow.apk"
Assert-Step 'Verify'
Write-Host "Created: $out/Starflow.apk"


