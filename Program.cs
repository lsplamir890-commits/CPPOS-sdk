// See https://aka.ms/new-console-template for more information
using System.Diagnostics;
using System.Reflection;
using Microsoft.VisualBasic.FileIO;
namespace sdk
{
    public class Cppos
    {
        public static string[] args = Environment.GetCommandLineArgs();

        public static string exe = AppContext.BaseDirectory;
        public static string xorriso = $"{exe}\\cppos.iso.builder\\xorriso.exe";
        public static int Main()
        {
            if(args.Length < 2)
            {

                    
                
                       
                    
                Console.WriteLine("Incorrect usage. You can use cppos_sdk as the following commands:\ncppos_sdk <project name> - to create an project\ncppos_sdk -build - to build an project\ncppos_sdk -test - To test an project");
                return 1;
            }
            if(args[1] == "-build")
            {
                int result = buildenv();
                return result;
            }
            if(args[1] == "-test")
            {
                int result = buildenv(true);
                return result;
            }
            Directory.CreateDirectory($"{args[1]}/obj");
            foreach (string file in Directory.GetFiles($"{exe}/cppos.project.template", "*"))
            {
                File.Copy($"{exe}/cppos.project.template/{Path.GetFileName($"{file}")}", $"{args[1]}/{Path.GetFileName(file)}", true);
            }
            foreach (string Direc in Directory.GetDirectories($"{exe}/cppos.project.template", "*"))
            {
                FileSystem.CopyDirectory($"{exe}/cppos.project.template/{Path.GetFileName($"{Direc}")}", $"{args[1]}/{Path.GetFileName(Direc)}", true);
            }
            File.WriteAllText($"{args[1]}/cppos.csl", $"{args[1]}");
            return 0;
        }
        
        public static int buildenv(bool testing = false)
        {
            string projnm = File.ReadAllText("cppos.csl");
            Directory.SetCurrentDirectory("util");
            if(testing)
            {
                string sdkDir = exe.TrimEnd('\\');
                 Console.WriteLine($"Started testing {projnm} using qemu");
                Process test = Process.Start("cmd.exe", $"/c \"test.bat {sdkDir}\"");
                test.WaitForExit();
                Console.WriteLine($"Stopped testing {projnm}");
                return 0;
            }
            Console.WriteLine($"Building {projnm} to directory {projnm}/bin/cppos");
            Console.WriteLine("Started build for x64 uefi");
            Directory.CreateDirectory("bin/cppos");
            
            Process build = Process.Start("cmd.exe", "/c \"r.cmd\"");
            build.WaitForExit();
            Directory.SetCurrentDirectory("..");
            string nvVarsPath = "bin/cppos/isoroot/NvVars";
            if (File.Exists(nvVarsPath))
            {
                File.Delete(nvVarsPath);
            }

            Process iso = Process.Start(xorriso, @$"-report_about SORRY  -as mkisofs -R -r -J --efi-boot boot/limine/limine-uefi-cd.bin -efi-boot-part --efi-boot-image --protective-msdos-label bin/cppos/isoroot -o bin/cppos/{projnm}.iso");
            iso.WaitForExit();
            return 0;
        }

            
        
    }
}
