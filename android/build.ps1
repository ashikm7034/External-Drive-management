$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot\..
if(!$env:JAVA_HOME){$env:JAVA_HOME='C:\Program Files\Android\Android Studio\jbr'}
$env:Path="$env:JAVA_HOME\bin;$env:Path"
$sdk=$env:ANDROID_HOME
if(!$sdk){$sdk="$env:LOCALAPPDATA\Android\Sdk"}
$bt="$sdk\build-tools\36.0.0"
$lib="$sdk\platforms\android-36\android.jar"
New-Item -ItemType Directory -Force out/apk/classes,out/apk/dex,out/apk/res | Out-Null
function Invoke-CheckedTool { $tool=$args[0]; $params=$args[1..($args.Length-1)]; & $tool @params; if($LASTEXITCODE){throw "$tool failed"}}
Invoke-CheckedTool "$bt\aapt2.exe" compile --dir android/res -o out/apk/res
$resFiles = @(Get-ChildItem out/apk/res -File | ForEach-Object { "out/apk/res/$($_.Name)" })
Invoke-CheckedTool "$bt\aapt2.exe" link -o out/apk/base.apk -I $lib --manifest android/AndroidManifest.xml @resFiles
Invoke-CheckedTool javac -encoding UTF-8 -source 8 -target 8 -classpath "$lib;out/deps/zxing.jar" -d out/apk/classes android/Main.java android/Downloads.java android/DriveBrowser.java
Invoke-CheckedTool jar cf out/apk/main.jar -C out/apk/classes .
Invoke-CheckedTool "$bt\d8.bat" --min-api 26 --lib $lib --output out/apk/dex out/apk/main.jar out/deps/zxing.jar
Invoke-CheckedTool jar uf out/apk/base.apk -C out/apk/dex classes.dex
Invoke-CheckedTool "$bt\zipalign.exe" -f 4 out/apk/base.apk out/apk/aligned.apk
if(!(Test-Path out/apk/local.p12)){
 $pass=[Guid]::NewGuid().ToString('N')
 Set-Content out/apk/local.pass $pass -Encoding ascii
 & keytool -genkeypair -alias local -keystore out/apk/local.p12 -storepass $pass -keyalg RSA -keysize 2048 -validity 3650 -dname "CN=DriveX Local Build"
}
Invoke-CheckedTool "$bt\apksigner.bat" sign --ks out/apk/local.p12 --ks-pass file:out/apk/local.pass --out out/DriveX-Android-0.7.apk out/apk/aligned.apk
Invoke-CheckedTool "$bt\apksigner.bat" verify --verbose out/DriveX-Android-0.7.apk
