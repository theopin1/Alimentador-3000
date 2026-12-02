<?php

namespace Tests\Feature\Api\V1;

use App\Models\Device;
use App\Models\User;
use Illuminate\Foundation\Testing\RefreshDatabase;
use Laravel\Sanctum\Sanctum;
use PHPUnit\Framework\Attributes\Group;
use Tests\TestCase;

/**
 * Spec 002: só o dono do dispositivo mexe nos alertas dele (AC-TEL-12, caracterização).
 */
class AlertAuthorizationTest extends TestCase
{
    use RefreshDatabase;

    #[Group('AC-TEL-12')]
    public function test_user_cannot_touch_alerts_of_other_users_device(): void
    {
        $device = Device::factory()->pairedTo(User::factory()->create())->create();
        $alert = $device->alerts()->create(['type' => 'low_reservoir', 'message' => 'Ração baixa', 'severity' => 'critical']);
        Sanctum::actingAs(User::factory()->create());

        $this->putJson("/api/v1/alerts/{$alert->id}/read")->assertForbidden();
        $this->putJson("/api/v1/alerts/{$alert->id}/resolve")->assertForbidden();

        $alert->refresh();
        $this->assertFalse((bool) $alert->is_read);
        $this->assertNull($alert->resolved_at);
    }
}
