$root = 'd:\workspace\Tesetspace\UE\NaniteInUE5.5.4\learning_notes\_site'
$listener = [System.Net.HttpListener]::new()
$listener.Prefixes.Add('http://localhost:7654/')
$listener.Start()
Write-Host "Serving on http://localhost:9876/"
while ($listener.IsListening) {
    $ctx = $listener.GetContext()
    $path = $ctx.Request.Url.LocalPath.TrimStart('/')
    if ($path -eq '') { $path = 'index.html' }
    $file = Join-Path $root $path
    if (Test-Path $file -PathType Leaf) {
        $bytes = [System.IO.File]::ReadAllBytes($file)
        $ctx.Response.ContentType = if ($path -like '*.html') { 'text/html' } elseif ($path -like '*.css') { 'text/css' } elseif ($path -like '*.js') { 'application/javascript' } else { 'application/octet-stream' }
        $ctx.Response.OutputStream.Write($bytes, 0, $bytes.Length)
    } else {
        $ctx.Response.StatusCode = 404
    }
    $ctx.Response.Close()
}
