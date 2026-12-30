#Requires -Version 7.0
param(
    [string]$Sdk = $env:ANDROID_HOME,
    [string]$BuildTools = '35.0.0',
    [string]$Ndk, [string]$Tools, [string]$PlatformResources, [string]$DemoKey
)
$ErrorActionPreference='Stop'
# 我方修改：从根目录 gradle.properties 读取包名与版本，与 Gradle 构建保持一致
$appProps=@{}
Get-Content (Join-Path $PSScriptRoot 'gradle.properties') -Encoding utf8 | ForEach-Object {
    if ($_ -match '^\s*([^#=]+?)\s*=\s*(.+?)\s*$'){ $appProps[$Matches[1]]=$Matches[2] }
}
$AppPackage=if($appProps['appPackage']){$appProps['appPackage']}else{'com.example.quotafloat'}
$VersionCode=if($appProps['appVersionCode']){$appProps['appVersionCode']}else{'1'}
$VersionName=if($appProps['appVersionName']){$appProps['appVersionName']}else{'1.0.0'}
if (!$Sdk){$Sdk=$env:ANDROID_SDK_ROOT}
if (!$Sdk){$Sdk=Join-Path $env:LOCALAPPDATA 'Android\Sdk'}
if (!$Ndk){$Ndk=Join-Path $Sdk 'ndk\27.2.12479018'}
if (!$Tools){$Tools=Join-Path $Sdk "build-tools\$BuildTools"}
if (!$PlatformResources){$PlatformResources=Join-Path $Sdk 'platforms\android-35\android.jar'}
$tc=Join-Path $Ndk 'toolchains\llvm\prebuilt\windows-x86_64\bin'
$glue=Join-Path $Ndk 'sources\android\native_app_glue'
$main=Join-Path $PSScriptRoot 'app\src\main'
# 我方修改：cpp 下按上游/新增分层（starflow/ 上游原样，platform/ ui_state/ bridge/ 我方新增）
$cpp="$main\cpp";$star="$cpp\starflow";$ig="$star\imgui";$out="$PSScriptRoot\build-native"
foreach($file in @("$tc\clang++.exe","$glue\android_native_app_glue.c","$Tools\aapt2.exe","$Tools\zipalign.exe","$Tools\lib\apksigner.jar",$PlatformResources)){
    if(!(Test-Path -LiteralPath $file)){throw "Cannot find $file"}
}
foreach($command in @('java','keytool')){Get-Command $command -ErrorAction Stop | Out-Null}
function Assert-Step($what){if($LASTEXITCODE -ne 0){throw "$what failed ($LASTEXITCODE)"}}
$targets=[ordered]@{'arm64-v8a'='aarch64-linux-android26';'x86_64'='x86_64-linux-android26'}
$cppFiles=@("$cpp/main.cpp","$cpp/platform/render_core.cpp","$cpp/ui_state/ui_state_json.cpp","$cpp/ui_state/fake_ui_state.cpp","$cpp/bridge/jni_bridge.cpp","$star/starflow.cpp","$ig/imgui.cpp","$ig/imgui_tables.cpp","$ig/imgui_widgets.cpp","$ig/imgui_draw.cpp","$ig/backends/imgui_impl_android.cpp","$ig/backends/imgui_impl_opengl3.cpp")
foreach($abi in $targets.Keys){
    Write-Host "Building $abi"
    $lib="$out/lib/$abi";New-Item -ItemType Directory -Force -Path $lib | Out-Null
    $common=@("--target=$($targets[$abi])","-I$cpp","-I$star","-I$ig","-I$ig/backends","-I$glue","-fPIC","-O2","-ffunction-sections","-fdata-sections","-DNDEBUG","-DIMGUI_IMPL_OPENGL_ES3")
    & "$tc/clang.exe" @common -c "$glue/android_native_app_glue.c" -o "$out/glue-$abi.o"
    Assert-Step 'Glue'
    & "$tc/clang++.exe" @common -std=c++17 -shared -static-libstdc++ @cppFiles "$out/glue-$abi.o" -u ANativeActivity_onCreate '-Wl,-soname,libstarflow.so' '-Wl,--gc-sections,--no-undefined,-z,max-page-size=16384' -landroid -llog -lEGL -lGLESv3 -o "$lib/libstarflow.so"
    Assert-Step "Native compile for $abi"
    & "$tc/llvm-strip.exe" --strip-unneeded "$lib/libstarflow.so"
    Assert-Step 'Strip'
}
[xml]$manifest=Get-Content "$main/AndroidManifest.xml" -Raw -Encoding utf8
# 我方修改：包名改为集中配置变量（原硬编码 studio.starflow.panel）
$manifest.DocumentElement.SetAttribute('package',$AppPackage)
$manifest.Save("$out/AndroidManifest.xml")
& "$Tools/aapt2.exe" compile --dir "$main/res" -o "$out/compiled.zip"
Assert-Step 'Compile resources'
# 我方修改：版本号改为集中配置变量（原硬编码 2 / 2.0）
& "$Tools/aapt2.exe" link -I $PlatformResources --manifest "$out/AndroidManifest.xml" --min-sdk-version 26 --target-sdk-version 35 --version-code $VersionCode --version-name $VersionName -A "$main/assets" -o "$out/unsigned.apk" "$out/compiled.zip"
Assert-Step 'Link resources'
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
