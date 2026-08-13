param(
    [int]$Port = 8000
)

$GeneratedSite = Join-Path $PSScriptRoot "_site"
$SiteDirectory = if (Test-Path (Join-Path $GeneratedSite "index.html")) {
    $GeneratedSite
} else {
    $PSScriptRoot
}
if (-not (Test-Path (Join-Path $SiteDirectory "index.html"))) {
    throw "站点不存在。请先在 learning_notes 目录运行：python build_site.py"
}

Write-Host "Serving $SiteDirectory at http://localhost:$Port/"
python -m http.server $Port --directory $SiteDirectory
