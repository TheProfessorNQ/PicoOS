[CmdletBinding()]
param([Parameter(Mandatory)][string]$ElfPath,[Parameter(Mandatory)][string]$Objdump)
$ErrorActionPreference='Stop'
function Read-Function([string]$Name) {
    $body=(& $Objdump -d "--disassemble=$Name" $ElfPath | Out-String)
    if($LASTEXITCODE -or $body -notmatch "<$Name>:"){throw "Missing allocator function $Name"}
    return $body
}
# Inspect the linked image, not just declarations: newlib's default hooks are
# no-ops, so a snapshot would otherwise race the other core's allocation work.
if((Read-Function '__malloc_lock') -notmatch '<[^>]*recursive_mutex_enter_blocking[^>]*>'){
    throw 'libc allocator lock is not the resident recursive mutex hook'
}
if((Read-Function '__malloc_unlock') -notmatch '<[^>]*recursive_mutex_exit[^>]*>'){
    throw 'libc allocator unlock is not the resident recursive mutex hook'
}
foreach($name in @('_malloc_r','_free_r','_realloc_r','_mallinfo_r')) {
    $body=Read-Function $name
    if($body -notmatch '<__malloc_lock>' -or $body -notmatch '<__malloc_unlock>'){
        throw "$name does not share the snapshot's allocator lock"
    }
}
Write-Output 'libc snapshot safety: allocator and mallinfo share resident recursive lock'
