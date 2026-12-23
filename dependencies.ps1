param([switch]$Android)
$ErrorActionPreference='Stop'
Push-Location $PSScriptRoot
try{
 New-Item -ItemType Directory -Force out/deps | Out-Null
 function Get-VerifiedDependency($uri,$file,$checksum){
  if(!(Test-Path $file)){Invoke-WebRequest $uri -OutFile $file -UseBasicParsing}
  if((Get-FileHash $file).Hash -ne $checksum){throw "Package checksum mismatch: $file"}
 }
 Get-VerifiedDependency 'https://api.nuget.org/v3-flatcontainer/qrcoder/1.6.0/qrcoder.1.6.0.nupkg' 'out/deps/qr.zip' 'D84BFFE9DECF1FA2B8755610407959F998209029C3B6B95A1B282CEB9983A36F'
 Expand-Archive out/deps/qr.zip out/deps/qr -Force
 if($Android){
  Get-VerifiedDependency 'https://repo.maven.apache.org/maven2/com/google/zxing/core/3.5.3/core-3.5.3.jar' 'out/deps/zxing.jar' '8D8064C1636FDAEF7189DD9055C7D59950A8940A12F2293956446EC3C109FD82'
 }
}finally{Pop-Location}
