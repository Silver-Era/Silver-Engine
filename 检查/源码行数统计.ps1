# 白银纪元源码行数统计
# 用法：powershell -ExecutionPolicy Bypass -File "D:\agent\working_station\silver_era\检查\源码行数统计.ps1"
# 口径：
#   总行数   = 文件全部行（含空行与纯空白行）
#   有效行   = 去掉空行 / 纯空白行后的行数 = 代码行 + 注释行 + 混合行
#   代码行   = 整行只有代码（不含注释）
#   注释行   = 整行只有注释（含跨行块注释的中间行）
#   混合行   = 同一行同时含代码与注释（在有效行中只计一次，额外单列）
#   字符串 / 字符字面量内的 // 与 /* 按代码处理，不视为注释
#   统计范围 = Engine/EngineFoundation、Engine/EngineSystem、Engine/EngineRenderer
#              Application/Test（主程序）、Application/Test/tests/Foundation、Renderer、System（三套件各自独立，避免与主程序重复计数）
#              Application/Editor、Application/Game/Sliver-Era、Application/Game/星屑弹幕
#              （与当前工程树一致，各层按自带的 CMakeLists.txt 划分）
#   排除目录 = external（第三方副本）、out/build（构建产物）、Debug/Release（产物拷贝）、版本缓存（下层头快照）、.git/.vs/.cyrene/.trae 等工具目录
#   源码后缀 = .h .hpp .hxx .c .cpp .cc .cxx .inl .glsl .vert .frag .comp .geom .tesc .tese
#   明细分组 = 层内以 src / source 为源码根，按模块目录汇总；源码根下最多取两级目录

param(
    [string]$Root = "d:\代码仓库\白银纪元"
)

$extensions = @('.h', '.hpp', '.hxx', '.c', '.cpp', '.cc', '.cxx', '.inl',
                '.glsl', '.vert', '.frag', '.comp', '.geom', '.tesc', '.tese')
$excludeNames = @('external', 'out', 'build', 'debug', 'release',
                  '.git', '.vs', '.cyrene', '.trae', 'node_modules', '下层依赖', '版本缓存')
$sourceRootNames = @('src', 'source')

# 各层（相对项目根）；Skip 为该层内不再纳入统计的子路径（避免与独立列出的套件重复计数）
$layers = @(
    [pscustomobject]@{ Path = 'Engine\EngineFoundation'; Skip = @() },
    [pscustomobject]@{ Path = 'Engine\EngineSystem'; Skip = @() },
    [pscustomobject]@{ Path = 'Engine\EngineRenderer'; Skip = @() },
    [pscustomobject]@{ Path = 'Application\Test'; Skip = @('tests') },
    [pscustomobject]@{ Path = 'Application\Test\tests\Foundation'; Skip = @() },
    [pscustomobject]@{ Path = 'Application\Test\tests\Renderer'; Skip = @() },
    [pscustomobject]@{ Path = 'Application\Test\tests\System'; Skip = @() },
    [pscustomobject]@{ Path = 'Application\Editor'; Skip = @() },
    [pscustomobject]@{ Path = 'Application\Game\Sliver-Era'; Skip = @() },
    [pscustomobject]@{ Path = 'Application\Game\星屑弹幕'; Skip = @() }
)

# 判断路径中是否包含被排除目录
function Test_Excluded([string]$relative_path)
{
    $parts = $relative_path -split '[\\/]'
    foreach ($part in $parts)
    {
        if ($excludeNames -contains $part.ToLower())
        {
            return $true
        }
    }
    return $false
}

# 判断相对路径是否落在本层的排除子路径内
function Test_Skipped([string]$relative_path, $skip_paths)
{
    $normalized = $relative_path -replace '/', '\'
    foreach ($skip in $skip_paths)
    {
        if ($normalized -eq $skip -or $normalized.StartsWith($skip + '\', [System.StringComparison]::OrdinalIgnoreCase))
        {
            return $true
        }
    }
    return $false
}

# 收集某层下的源码文件（返回相对该层的路径）
function Get_Source_Files([string]$layer_full, $skip_paths)
{
    $items = New-Object System.Collections.Generic.List[string]
    if (-not (Test-Path $layer_full))
    {
        return ,$items
    }
    $files = Get-ChildItem -Path $layer_full -Recurse -File -ErrorAction SilentlyContinue
    foreach ($file in $files)
    {
        if ($extensions -notcontains $file.Extension.ToLower())
        {
            continue
        }
        $relative = $file.FullName.Substring($layer_full.Length + 1)
        if (Test_Excluded $relative)
        {
            continue
        }
        if (Test_Skipped $relative $skip_paths)
        {
            continue
        }
        $items.Add($relative)
    }
    return ,$items
}

# 分组长名（相对层路径 → 模块分组）
function Get_Group_Name([string]$relative)
{
    $parts = $relative -split '[\\/]'
    $dir_parts = @($parts | Select-Object -First ($parts.Length - 1))
    # 若源码文件直接位于层根
    if ($dir_parts.Length -eq 0)
    {
        return '(根)'
    }
    # 在目录路径中定位源码根
    $root_index = -1
    for ($i = 0; $i -lt $dir_parts.Length; $i += 1)
    {
        if ($sourceRootNames -contains $dir_parts[$i].ToLower())
        {
            $root_index = $i
            break
        }
    }
    # 层内无源码根目录时按首级目录汇总
    if ($root_index -lt 0)
    {
        return $dir_parts[0]
    }
    # 源码根下最多取两级目录
    $last = [Math]::Min($root_index + 2, $dir_parts.Length - 1)
    return (@($dir_parts[0..$last]) -join '/')
}

# 统计单个文件（区分代码行 / 纯注释行 / 同行混合行）
function Get_File_Counts([string]$full_path)
{
    $lines = [System.IO.File]::ReadAllLines($full_path, [System.Text.Encoding]::UTF8)
    $total = $lines.Length
    $code_lines = 0
    $comment_lines = 0
    $mixed_lines = 0
    # 跨行块注释状态
    $in_block_comment = $false
    foreach ($line in $lines)
    {
        $code_chars = 0
        $comment_chars = 0
        # 行内字符串 / 字符字面量状态
        $in_string = $false
        $in_char = $false
        $i = 0
        $length = $line.Length
        while ($i -lt $length)
        {
            $ch = $line[$i]
            # 位于块注释内部
            if ($in_block_comment)
            {
                # 遇到块注释结束标记
                if ($ch -eq '*' -and ($i + 1) -lt $length -and $line[$i + 1] -eq '/')
                {
                    $comment_chars += 2
                    $in_block_comment = $false
                    $i += 2
                }
                else
                {
                    $comment_chars += 1
                    $i += 1
                }
                continue
            }
            # 位于字符串内部
            if ($in_string)
            {
                $code_chars += 1
                # 转义序列整体计入代码
                if ($ch -eq '\' -and ($i + 1) -lt $length)
                {
                    $code_chars += 1
                    $i += 2
                    continue
                }
                # 字符串结束
                if ($ch -eq '"')
                {
                    $in_string = $false
                }
                $i += 1
                continue
            }
            # 位于字符字面量内部
            if ($in_char)
            {
                $code_chars += 1
                # 转义序列整体计入代码
                if ($ch -eq '\' -and ($i + 1) -lt $length)
                {
                    $code_chars += 1
                    $i += 2
                    continue
                }
                # 字符字面量结束
                if ($ch -eq "'")
                {
                    $in_char = $false
                }
                $i += 1
                continue
            }
            # 位于普通代码状态，检查注释起始
            if ($ch -eq '/' -and ($i + 1) -lt $length)
            {
                # 行注释：本行剩余内容全部为注释
                if ($line[$i + 1] -eq '/')
                {
                    $comment_chars += ($length - $i)
                    break
                }
                # 块注释起始
                if ($line[$i + 1] -eq '*')
                {
                    $comment_chars += 2
                    $in_block_comment = $true
                    $i += 2
                    continue
                }
            }
            # 字符串字面量起始
            if ($ch -eq '"')
            {
                $in_string = $true
                $code_chars += 1
                $i += 1
                continue
            }
            # 字符字面量起始
            if ($ch -eq "'")
            {
                $in_char = $true
                $code_chars += 1
                $i += 1
                continue
            }
            # 普通代码字符（空白不参与计数）
            if (-not [char]::IsWhiteSpace($ch))
            {
                $code_chars += 1
            }
            $i += 1
        }

        $has_code = $code_chars -gt 0
        $has_comment = $comment_chars -gt 0
        # 同行同时含代码与注释
        if ($has_code -and $has_comment)
        {
            $mixed_lines += 1
        }
        # 仅含代码
        elseif ($has_code)
        {
            $code_lines += 1
        }
        # 仅含注释
        elseif ($has_comment)
        {
            $comment_lines += 1
        }
    }
    $effective = $code_lines + $comment_lines + $mixed_lines
    return @{
        Total = $total
        Effective = $effective
        Code = $code_lines
        Comment = $comment_lines
        Mixed = $mixed_lines
    }
}

$overall_files = 0
$overall_total = 0
$overall_effective = 0
$overall_code = 0
$overall_comment = 0
$overall_mixed = 0
$layer_rows = New-Object System.Collections.Generic.List[object]
$group_rows = New-Object System.Collections.Generic.List[object]

foreach ($layer_item in $layers)
{
    $layer = $layer_item.Path
    $layer_full = Join-Path $Root $layer
    $relative_files = Get_Source_Files $layer_full $layer_item.Skip
    $layer_files = 0
    $layer_total = 0
    $layer_effective = 0
    $layer_code = 0
    $layer_comment = 0
    $layer_mixed = 0

    $groups = @{}
    foreach ($relative in $relative_files)
    {
        $counts = Get_File_Counts (Join-Path $layer_full $relative)
        $layer_files += 1
        $layer_total += $counts.Total
        $layer_effective += $counts.Effective
        $layer_code += $counts.Code
        $layer_comment += $counts.Comment
        $layer_mixed += $counts.Mixed

        $group = Get_Group_Name $relative
        if (-not $groups.ContainsKey($group))
        {
            $groups[$group] = @{ Files = 0; Total = 0; Effective = 0; Code = 0; Comment = 0; Mixed = 0 }
        }
        $groups[$group].Files += 1
        $groups[$group].Total += $counts.Total
        $groups[$group].Effective += $counts.Effective
        $groups[$group].Code += $counts.Code
        $groups[$group].Comment += $counts.Comment
        $groups[$group].Mixed += $counts.Mixed
    }

    $overall_files += $layer_files
    $overall_total += $layer_total
    $overall_effective += $layer_effective
    $overall_code += $layer_code
    $overall_comment += $layer_comment
    $overall_mixed += $layer_mixed

    $layer_rows.Add([pscustomobject]@{
        Layer = $layer
        Files = $layer_files
        Total = $layer_total
        Effective = $layer_effective
        Code = $layer_code
        Comment = $layer_comment
        Mixed = $layer_mixed
    })

    foreach ($key in ($groups.Keys | Sort-Object))
    {
        $group_rows.Add([pscustomobject]@{
            Layer = $layer
            Group = $key
            Files = $groups[$key].Files
            Total = $groups[$key].Total
            Effective = $groups[$key].Effective
            Code = $groups[$key].Code
            Comment = $groups[$key].Comment
            Mixed = $groups[$key].Mixed
        })
    }
}

Write-Output "===== 白银纪元 · 源码行数统计 ====="
Write-Output ("项目根：{0}" -f $Root)
Write-Output "口径：总行数含空行；有效行 = 非空非纯空白行；代码行 = 仅代码；注释行 = 仅注释；混合行 = 同行含代码与注释（计入有效行一次）"
Write-Output "      字符串 / 字符字面量内的注释符号按代码处理；已排除 external / out / build / Debug / Release / 版本缓存 / 工具目录"
Write-Output ""

Write-Output "【总计】"
Write-Output ("  文件数   : {0}" -f $overall_files)
Write-Output ("  总行数   : {0}" -f $overall_total)
Write-Output ("  有效行   : {0}" -f $overall_effective)
Write-Output ("    代码行 : {0}" -f $overall_code)
Write-Output ("    注释行 : {0}" -f $overall_comment)
Write-Output ("    混合行 : {0}" -f $overall_mixed)
Write-Output ""

Write-Output "【各层汇总】"
$layer_rows | Format-Table -AutoSize Layer, Files, Total, Effective, Code, Comment, Mixed
Write-Output ""

Write-Output "【各模块明细】"
$group_rows | Sort-Object Effective -Descending | Format-Table -AutoSize Layer, Group, Files, Total, Effective, Code, Comment, Mixed
