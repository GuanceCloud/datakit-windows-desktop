using Guance.Windows;
using Guance.Windows.Queue;

var config = new GuanceConfig
{
    CacheDirectory = args[0], RumAppId = "process-app", DatakitUrl = "http://127.0.0.1:1",
    Cache = new CacheOptions { MaxBatchItems = 1 }
};
await using (var queue = new BatchFileRumQueue(config))
{
    await queue.EnqueueAsync("child-owned\n", CancellationToken.None);
    var lease = await queue.AcquireAsync(CancellationToken.None) ?? throw new Exception("No lease");
    Console.WriteLine(lease.LeaseId);
    Console.Out.Flush();
    await Console.In.ReadLineAsync();
}
