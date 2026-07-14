param(
    [string]$TextDirectory = (Join-Path $PSScriptRoot '..\text')
)

$ErrorActionPreference = 'Stop'

$null = [System.Reflection.Assembly]::LoadWithPartialName('System.Drawing')

function New-PanelDrawingsIcon {
    param(
        [Parameter(Mandatory = $true)]
        [int]$Size,

        [Parameter(Mandatory = $true)]
        [string]$Path
    )

    $bitmap = [System.Drawing.Bitmap]::new(
        $Size,
        $Size,
        [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)

    try {
        $graphics.Clear([System.Drawing.Color]::Transparent)
        $graphics.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
        $graphics.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality

        $scale = $Size / 32.0
        $green = [System.Drawing.Color]::FromArgb(255, 34, 163, 82)
        $darkGreen = [System.Drawing.Color]::FromArgb(255, 20, 112, 55)
        $paper = [System.Drawing.Color]::FromArgb(255, 255, 255, 255)
        $paperBack = [System.Drawing.Color]::FromArgb(255, 214, 245, 224)

        $greenBrush = [System.Drawing.SolidBrush]::new($green)
        $backBrush = [System.Drawing.SolidBrush]::new($paperBack)
        $paperBrush = [System.Drawing.SolidBrush]::new($paper)
        $linePen = [System.Drawing.Pen]::new($darkGreen, [Math]::Max(1.0, 1.6 * $scale))

        try {
            $graphics.FillEllipse(
                $greenBrush,
                [single](1.0 * $scale),
                [single](1.0 * $scale),
                [single](30.0 * $scale),
                [single](30.0 * $scale))

            $graphics.FillRectangle(
                $backBrush,
                [single](9.0 * $scale),
                [single](6.0 * $scale),
                [single](14.0 * $scale),
                [single](18.0 * $scale))
            $graphics.FillRectangle(
                $paperBrush,
                [single](7.0 * $scale),
                [single](9.0 * $scale),
                [single](16.0 * $scale),
                [single](17.0 * $scale))

            foreach ($y in 14.0, 18.0, 22.0) {
                $graphics.DrawLine(
                    $linePen,
                    [single](10.0 * $scale),
                    [single]($y * $scale),
                    [single](20.0 * $scale),
                    [single]($y * $scale))
            }
        }
        finally {
            $greenBrush.Dispose()
            $backBrush.Dispose()
            $paperBrush.Dispose()
            $linePen.Dispose()
        }

        $bitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $graphics.Dispose()
        $bitmap.Dispose()
    }
}

$resourceDirectories = @(
    [System.IO.Path]::Combine($TextDirectory, 'resource'),
    [System.IO.Path]::Combine($TextDirectory, 'russian', 'resource'),
    [System.IO.Path]::Combine($TextDirectory, 'usascii', 'resource')
)

foreach ($resourceDirectory in $resourceDirectories) {
    $null = [System.IO.Directory]::CreateDirectory($resourceDirectory)
    New-PanelDrawingsIcon -Size 16 -Path (
        [System.IO.Path]::Combine($resourceDirectory, 'panel_drawings.png'))
    New-PanelDrawingsIcon -Size 32 -Path (
        [System.IO.Path]::Combine($resourceDirectory, 'panel_drawings_large.png'))
}
