using System.Net.Sockets;

namespace IndustrialFieldDataAcquisitionTerminal;

internal static class NetworkConnectionRetry
{
    internal static async Task ExecuteAsync(Func<CancellationToken,Task> connect, CancellationToken cancellationToken,
        TimeSpan? attemptTimeout=null, TimeSpan? delay=null, Action<int>? onAttempt=null)
    {
        var timeout=attemptTimeout ?? TimeSpan.FromSeconds(2.5);
        var pause=delay ?? TimeSpan.FromMilliseconds(350);
        for (var attempt=1; attempt<=3; ++attempt) {
            cancellationToken.ThrowIfCancellationRequested();
            onAttempt?.Invoke(attempt);
            using var perAttempt=CancellationTokenSource.CreateLinkedTokenSource(cancellationToken);
            perAttempt.CancelAfter(timeout);
            try { await connect(perAttempt.Token); return; }
            catch (OperationCanceledException) when (!cancellationToken.IsCancellationRequested) {
                if (attempt==3) throw new TimeoutException("连接超时，请检查网线、电脑网卡和板卡 IP。");
            }
            catch (SocketException ex) when (attempt<3 && IsTransient(ex.SocketErrorCode)) { }
            await Task.Delay(pause,cancellationToken);
        }
    }

    private static bool IsTransient(SocketError error) => error is SocketError.ConnectionRefused or
        SocketError.TimedOut or SocketError.HostUnreachable or SocketError.NetworkUnreachable or SocketError.NetworkDown;
}
