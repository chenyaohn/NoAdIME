# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 NoAdIME contributors
#
# Print the newest usable NoAdIME code-signing certificate thumbprint from the
# current user's personal store. The private key never leaves the Windows
# certificate store.

$ErrorActionPreference = 'Stop'

Add-Type -AssemblyName System.Security

$store = New-Object System.Security.Cryptography.X509Certificates.X509Store(
    'My',
    [System.Security.Cryptography.X509Certificates.StoreLocation]::CurrentUser)
$store.Open([System.Security.Cryptography.X509Certificates.OpenFlags]::ReadOnly)

try {
    $cert = $store.Certificates |
        Where-Object {
            $_.HasPrivateKey -and
            $_.FriendlyName -eq 'NoAdIME Code Signing' -and
            $_.NotAfter -gt (Get-Date)
        } |
        Sort-Object NotAfter -Descending |
        Select-Object -First 1
}
finally {
    $store.Close()
}

if ($null -eq $cert) {
    exit 2
}

$cert.Thumbprint
